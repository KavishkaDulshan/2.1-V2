#include "GroqClient.h"
#include <ArduinoJson.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "mbedtls/ssl.h"
#include <Preferences.h>
#include <driver/i2s.h>
#include "ChatUI.h"
#include "RobotEyes.h"
#include "RobotVoice.h"

extern Preferences preferences;
extern ChatUI chatUI;
extern RobotEyes eyes;

volatile bool GroqClient::is_tts_playing = false;
volatile float GroqClient::tts_level = 0;
volatile float GroqClient::tts_progress = 0;

enum ApiPhase {
    PHASE_NONE,
    PHASE_STT,
    PHASE_LLM,
    PHASE_TTS
};
static ApiPhase current_api_phase = PHASE_NONE;
static esp_http_client_handle_t persistent_client = NULL;

esp_err_t _http_event_handler(esp_http_client_event_t *evt);
esp_err_t _llm_stream_event_handler(esp_http_client_event_t *evt);
esp_err_t _tts_event_handler(esp_http_client_event_t *evt);

esp_err_t _unified_event_handler(esp_http_client_event_t *evt) {
    if (current_api_phase == PHASE_STT) return _http_event_handler(evt);
    if (current_api_phase == PHASE_LLM) return _llm_stream_event_handler(evt);
    if (current_api_phase == PHASE_TTS) return _tts_event_handler(evt);
    return ESP_OK;
}

// Groq's server has two certificates, and a new connection takes much longer with the one it would choose: the chip has
// hardware for RSA, but not for elliptic curves. After a failed connection, the next one accepts both
static bool hasConnectFailed = false;

static esp_err_t attachCertificates(void* config) {
    static const int RSA_SUITES[] = {MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, 0};
    static const mbedtls_ecp_group_id CURVES[] = {MBEDTLS_ECP_DP_SECP256R1, MBEDTLS_ECP_DP_NONE};
    if (!hasConnectFailed) {
        mbedtls_ssl_conf_ciphersuites((mbedtls_ssl_config*)config, RSA_SUITES);
        mbedtls_ssl_conf_curves((mbedtls_ssl_config*)config, CURVES);
    }
    return esp_crt_bundle_attach(config);
}

void GroqClient::init() {
    if (persistent_client == NULL) {
        esp_http_client_config_t config = {
            .url = "https://api.groq.com",
            .cert_pem = NULL,
            .timeout_ms = 30000,
            .event_handler = _unified_event_handler,
            .crt_bundle_attach = attachCertificates,
            .keep_alive_enable = true
        };
        persistent_client = esp_http_client_init(&config);
    }
}

int GroqClient::checkApiKey(const String& key) {
    // TLS buffers use scarce internal RAM, so drop the idle connection first
    if (persistent_client != NULL) esp_http_client_close(persistent_client);

    esp_http_client_config_t config = {};
    config.url = "https://api.groq.com/openai/v1/models";
    config.timeout_ms = 15000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) return -1;

    String authHeader = "Bearer " + key;
    esp_http_client_set_header(client, "Authorization", authHeader.c_str());
    esp_http_client_perform(client);
    int statusCode = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    Serial.printf("[KEY] HTTP status: %d\n", statusCode);
    return statusCode;
}

void GroqClient::generateWavHeader(uint8_t* header, uint32_t sampleRate, uint16_t bitsPerSample, uint16_t channels, uint32_t dataSize) {
    uint32_t fileSize = dataSize + 36;
    uint32_t byteRate = sampleRate * channels * (bitsPerSample / 8);
    uint16_t blockAlign = channels * (bitsPerSample / 8);

    // RIFF chunk descriptor
    header[0] = 'R'; header[1] = 'I'; header[2] = 'F'; header[3] = 'F';
    header[4] = (uint8_t)(fileSize & 0xFF);
    header[5] = (uint8_t)((fileSize >> 8) & 0xFF);
    header[6] = (uint8_t)((fileSize >> 16) & 0xFF);
    header[7] = (uint8_t)((fileSize >> 24) & 0xFF);
    header[8] = 'W'; header[9] = 'A'; header[10] = 'V'; header[11] = 'E';

    // fmt sub-chunk
    header[12] = 'f'; header[13] = 'm'; header[14] = 't'; header[15] = ' ';
    header[16] = 16; header[17] = 0; header[18] = 0; header[19] = 0; // Subchunk1Size is 16 for PCM
    header[20] = 1; header[21] = 0; // AudioFormat (1 = PCM)
    header[22] = (uint8_t)channels; header[23] = 0;
    
    header[24] = (uint8_t)(sampleRate & 0xFF);
    header[25] = (uint8_t)((sampleRate >> 8) & 0xFF);
    header[26] = (uint8_t)((sampleRate >> 16) & 0xFF);
    header[27] = (uint8_t)((sampleRate >> 24) & 0xFF);

    header[28] = (uint8_t)(byteRate & 0xFF);
    header[29] = (uint8_t)((byteRate >> 8) & 0xFF);
    header[30] = (uint8_t)((byteRate >> 16) & 0xFF);
    header[31] = (uint8_t)((byteRate >> 24) & 0xFF);

    header[32] = (uint8_t)blockAlign; header[33] = 0;
    header[34] = (uint8_t)bitsPerSample; header[35] = 0;

    // data sub-chunk
    header[36] = 'd'; header[37] = 'a'; header[38] = 't'; header[39] = 'a';
    header[40] = (uint8_t)(dataSize & 0xFF);
    header[41] = (uint8_t)((dataSize >> 8) & 0xFF);
    header[42] = (uint8_t)((dataSize >> 16) & 0xFF);
    header[43] = (uint8_t)((dataSize >> 24) & 0xFF);
}

// Global buffer to hold HTTP response (JSON text)
static String http_response_buffer = "";
static unsigned long retryAfterMs = 0; // How long Groq refuses more requests

// --- TTS Binary Audio Buffer ---
#define TTS_STREAM_BUF_SIZE (256 * 1024) // 256KB streaming buffer in PSRAM
static uint8_t* tts_stream_buf = nullptr;
static volatile size_t tts_stream_write_ptr = 0;
static volatile size_t tts_stream_read_ptr = 0;
static volatile size_t tts_stream_count = 0;
static SemaphoreHandle_t tts_stream_mutex = NULL;
static volatile bool tts_is_downloading = false;
static volatile size_t tts_bytes_received = 0;

static bool tts_i2s_ready = false;

// Adds sound to the buffer, and waits for the playback task when it is full
static void queueSound(const uint8_t* data, size_t len) {
    while (len > 0) {
        xSemaphoreTake(tts_stream_mutex, portMAX_DELAY);
        size_t write_len = min(len, TTS_STREAM_BUF_SIZE - tts_stream_count);
        for (size_t i = 0; i < write_len; i++) {
            tts_stream_buf[tts_stream_write_ptr] = data[i];
            tts_stream_write_ptr = (tts_stream_write_ptr + 1) % TTS_STREAM_BUF_SIZE;
        }
        tts_stream_count += write_len;
        xSemaphoreGive(tts_stream_mutex);
        len -= write_len;
        data += write_len;
        if (len > 0) vTaskDelay(pdMS_TO_TICKS(5));
    }
}

// Event handler for binary TTS WAV response
esp_err_t _tts_event_handler(esp_http_client_event_t *evt) {
    switch (evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            if (esp_http_client_get_status_code(evt->client) != 200) { // An error message, not sound
                Serial.printf("[TTS] Error: %.*s\n", min(evt->data_len, 300), (const char*)evt->data);
                break;
            }
            if (evt->data_len > 0 && tts_stream_buf != nullptr) {
                uint8_t* data = (uint8_t*)evt->data;
                size_t len = evt->data_len;
                
                // Skip standard WAV header (44 bytes)
                if (tts_bytes_received < 44) {
                    size_t header_bytes = 44 - tts_bytes_received;
                    if (len <= header_bytes) {
                        tts_bytes_received += len;
                        break; 
                    } else {
                        data += header_bytes;
                        len -= header_bytes;
                        tts_bytes_received += header_bytes;
                    }
                }
                
                tts_bytes_received += len;
                queueSound(data, len);
            }
            break;
        default:
            break;
    }
    return ESP_OK;
}

esp_err_t _http_event_handler(esp_http_client_event_t *evt) {
    switch(evt->event_id) {
        case HTTP_EVENT_ON_HEADER:
            if (strcasecmp(evt->header_key, "retry-after") == 0) retryAfterMs = 1000UL * atol(evt->header_value);
            break;
        case HTTP_EVENT_ON_DATA:
            if (evt->data_len > 0) {
                // Ensure null termination safely or just append bytes
                char* temp = (char*)malloc(evt->data_len + 1);
                if (temp) {
                    memcpy(temp, evt->data, evt->data_len);
                    temp[evt->data_len] = '\0';
                    http_response_buffer += temp;
                    free(temp);
                }
            }
            break;
        default:
            break;
    }
    return ESP_OK;
}

String toAscii(const char* utf8); // main.cpp

static String llm_complete_response = "";
static String sse_buffer = "";
static bool is_parsing_tag = false;
static String tag_buffer = "";

esp_err_t _llm_stream_event_handler(esp_http_client_event_t *evt) {
    switch(evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            if (evt->data_len > 0) {
                char* temp = (char*)malloc(evt->data_len + 1);
                if (temp) {
                    memcpy(temp, evt->data, evt->data_len);
                    temp[evt->data_len] = '\0';
                    sse_buffer += temp;
                    free(temp);
                }
                
                int newline_idx;
                while ((newline_idx = sse_buffer.indexOf('\n')) >= 0) {
                    String line = sse_buffer.substring(0, newline_idx);
                    sse_buffer = sse_buffer.substring(newline_idx + 1);
                    
                    line.trim();
                    if (line.startsWith("data: ")) {
                        String jsonStr = line.substring(6);
                        if (jsonStr == "[DONE]") continue;
                        
                        DynamicJsonDocument doc(1024);
                        DeserializationError err = deserializeJson(doc, jsonStr);
                        if (!err) {
                            const char* delta = doc["choices"][0]["delta"]["content"]; // nullptr if missing or null
                            if (delta) {
                                String content = toAscii(delta);
                                
                                if (is_parsing_tag) {
                                    for (size_t c = 0; c < content.length(); c++) {
                                        if (tag_buffer.length() == 0 && content[c] != '[') {
                                            if (isspace(content[c]) || content[c] == '\n' || content[c] == '\r') {
                                                continue; // skip leading whitespace
                                            }
                                            // Doesn't start with [, abort parsing and dump
                                            Serial.printf("\n[DBG] Tag Parser Aborted! Found char: '%c' (0x%02X)\n", content[c], content[c]);
                                            is_parsing_tag = false;
                                            chatUI.appendLastMessage(content.substring(c));
                                            llm_complete_response += content.substring(c);
                                            break;
                                        }
                                        tag_buffer += content[c];
                                        if (content[c] == ']') {
                                            is_parsing_tag = false;
                                            // Parse emotion
                                            String emStr = tag_buffer.substring(1, tag_buffer.length() - 1);
                                            emStr.toUpperCase();
                                            Serial.println("[DBG] Emotion triggered: " + emStr);
                                            if (emStr == "HAPPY") eyes.setEmotion(HAPPY);
                                            else if (emStr == "ANGRY") eyes.setEmotion(ANGRY);
                                            else if (emStr == "SAD") eyes.setEmotion(SAD);
                                            else if (emStr == "SLEEPY") eyes.setEmotion(SLEEPY);
                                            else if (emStr == "INNOCENT") eyes.setEmotion(INNOCENT);
                                            else if (emStr == "DIZZY") eyes.setEmotion(DIZZY);
                                            else if (emStr == "PANIC") eyes.setEmotion(PANIC);
                                            else if (emStr == "LOVE") eyes.setEmotion(LOVE);
                                            else if (emStr == "EXCITED") eyes.setEmotion(EXCITED);
                                            else if (emStr == "CONFUSED") eyes.setEmotion(CONFUSED);
                                            else if (emStr == "NEUTRAL") eyes.setEmotion(NEUTRAL);
                                            
                                            // Stream the rest
                                            if (c + 1 < content.length()) {
                                                String remainder = content.substring(c + 1);
                                                if (remainder.startsWith(" ")) remainder = remainder.substring(1);
                                                chatUI.appendLastMessage(remainder);
                                                llm_complete_response += remainder;
                                            }
                                            break;
                                        }
                                    }
                                } else {
                                    chatUI.appendLastMessage(content);
                                    llm_complete_response += content;
                                }
                            }
                        }
                    } else if (line.startsWith("{")) { // Not a stream, so an error message
                        Serial.println("[LLM] Error: " + line.substring(0, 300));
                    }
                }
            }
            break;
        default:
            break;
    }
    return ESP_OK;
}

// --- SPEECH TO TEXT ---
// The recording is sent in pieces, as a file of unknown length, so that sending can start while the person still speaks
static const char* const STT_BOUNDARY = "----TwoPointOneQuestion";

// Groq limits the requests a day for each model. When the first one has none left, the second one helps out.
// It makes more mistakes, so the robot uses the first one again as soon as Groq allows it
static const char* const STT_MODEL = "whisper-large-v3";
static const char* const STT_BACKUP_MODEL = "whisper-large-v3-turbo";
static const UBaseType_t CONNECT_PRIORITY = 5; // One more than MultiNet
static bool usesBackupModel = false;
static unsigned long backupSinceMs = 0;

// One HTTP chunk: its size, the data and a line end, in one write so that it goes out at once
static bool sendChunk(const void* data, size_t length) {
    char chunk[GroqClient::MAX_AUDIO_PIECE * sizeof(int16_t) + 8];
    if (length == 0 || length > sizeof(chunk) - 8) return false; // An empty chunk would end the request
    int start = snprintf(chunk, sizeof(chunk), "%04x\r\n", (unsigned int)length);
    memcpy(chunk + start, data, length);
    memcpy(chunk + start + length, "\r\n", 2);
    int total = start + length + 2;
    return esp_http_client_write(persistent_client, chunk, total) == total;
}

bool GroqClient::beginTranscription() {
    if (persistent_client == NULL) GroqClient::init();
    if (usesBackupModel && millis() - backupSinceMs > retryAfterMs) usesBackupModel = false;
    http_response_buffer = "";
    current_api_phase = PHASE_STT;

    esp_http_client_set_url(persistent_client, "https://api.groq.com/openai/v1/audio/transcriptions");
    esp_http_client_set_method(persistent_client, HTTP_METHOD_POST);
    esp_http_client_set_post_field(persistent_client, NULL, 0);
    esp_http_client_delete_header(persistent_client, "Content-Length"); // Left over from the request before

    String authHeader = String("Bearer ") + preferences.getString("groq_key", "");
    String contentType = String("multipart/form-data; boundary=") + STT_BOUNDARY;
    esp_http_client_set_header(persistent_client, "Authorization", authHeader.c_str());
    esp_http_client_set_header(persistent_client, "Content-Type", contentType.c_str());

    String start = "";
    const char* const FIELDS[][2] = {{"model", usesBackupModel ? STT_BACKUP_MODEL : STT_MODEL}, {"language", "en"}, {"response_format", "json"}};
    for (auto& field : FIELDS) {
        start += String("--") + STT_BOUNDARY + "\r\nContent-Disposition: form-data; name=\"" + field[0] + "\"\r\n\r\n" + field[1] + "\r\n";
    }
    start += String("--") + STT_BOUNDARY + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"audio.wav\"\r\n"
             "Content-Type: audio/wav\r\n\r\n";
    uint8_t wavHeader[44];
    generateWavHeader(wavHeader, 16000, 16, 1, WAV_LENGTH_UNKNOWN);

    // A new connection needs a lot of calculating. Let it go before the keyword detection, whose buffer holds the sound until then
    UBaseType_t priority = uxTaskPriorityGet(NULL);
    vTaskPrioritySet(NULL, CONNECT_PRIORITY);
    esp_err_t err = esp_http_client_open(persistent_client, -1);
    vTaskPrioritySet(NULL, priority);
    hasConnectFailed = err == ESP_ERR_HTTP_CONNECT;

    if (err == ESP_OK && sendChunk(start.c_str(), start.length()) && sendChunk(wavHeader, sizeof(wavHeader))) return true;
    cancelTranscription();
    return false;
}

bool GroqClient::sendAudio(const int16_t* samples, size_t count) {
    if (sendChunk(samples, count * sizeof(int16_t))) return true;
    cancelTranscription();
    return false;
}

void GroqClient::cancelTranscription() {
    Serial.println("[STT] The connection broke off");
    esp_http_client_delete_header(persistent_client, "Transfer-Encoding");
    esp_http_client_close(persistent_client);
}

String GroqClient::finishTranscription() {
    String end = String("\r\n--") + STT_BOUNDARY + "--\r\n";
    if (!sendChunk(end.c_str(), end.length()) || esp_http_client_write(persistent_client, "0\r\n\r\n", 5) != 5) {
        cancelTranscription();
        return "[API_ERROR]";
    }
    esp_err_t err = esp_http_client_perform(persistent_client); // Everything has been sent, so this only reads the answer
    int statusCode = esp_http_client_get_status_code(persistent_client);
    esp_http_client_delete_header(persistent_client, "Transfer-Encoding");
    if (err != ESP_OK) esp_http_client_close(persistent_client); // The next request needs a new connection

    Serial.printf("[STT] HTTP status: %d\n", statusCode);

    String transcribedText = "";
    if (err == ESP_OK && statusCode == 200) {
        // Parse the compact JSON response on the HEAP to avoid stack overflow
        DynamicJsonDocument* doc = new DynamicJsonDocument(2048);
        if (!doc) {
            Serial.println("[STT] ERR: heap alloc for JSON doc failed!");
            return "";
        }
        DeserializationError error = deserializeJson(*doc, http_response_buffer);
        if (!error) {
            // With format=json, Whisper returns {"text": "..."} only
            transcribedText = (*doc)["text"].as<String>();
            transcribedText.trim();
            Serial.println("[STT] Transcription: '" + transcribedText + "'");
        } else {
            Serial.println("[STT] JSON parse error: " + String(error.c_str()));
            Serial.println("[STT] Raw (first 200): " + http_response_buffer.substring(0, 200));
        }
        delete doc;
    } else if (statusCode == 429 && !usesBackupModel) {
        Serial.println("[STT] No requests left, using the backup model");
        usesBackupModel = true;
        backupSinceMs = millis();
        transcribedText = "[API_ERROR]"; // So everything is sent again
    } else if (statusCode == 429) {
        Serial.println("\xF0\x9F\x9A\xAB [STT] RATE LIMIT HIT (HTTP 429)!");
        transcribedText = "[RATE_LIMITED]";
    } else {
        Serial.printf("\xE2\x9D\x8C [STT] Request failed. esp_err=%s, HTTP=%d\n", esp_err_to_name(err), statusCode);
        if (http_response_buffer.length() > 0) {
            Serial.println("[STT] Error (first 200): " + http_response_buffer.substring(0, 200));
        }
        transcribedText = "[API_ERROR]";
    }

    return transcribedText;
}

String GroqClient::chatCompletion(const std::vector<ChatMessage>& history, const String& systemContext) {
    if (history.empty()) return "";

    Serial.println("Sending conversational history to the chat model (esp_http_client)...");
    // Build JSON payload on the HEAP to avoid stack overflow from 8KB DynamicJsonDocument
    DynamicJsonDocument* doc = new DynamicJsonDocument(8192);
    if (!doc) {
        Serial.println("[LLM] ERR: heap alloc for JSON doc failed!");
        return "[API_ERROR]";
    }
    (*doc)["model"] = "openai/gpt-oss-20b";
    (*doc)["reasoning_effort"] = "low";    // This model thinks before it answers; keep that short
    (*doc)["include_reasoning"] = false;   // and do not send the thoughts to the robot
    
    JsonArray messages = doc->createNestedArray("messages");
    
    JsonObject sysMsg = messages.createNestedObject();
    sysMsg["role"] = "system";
    sysMsg["content"] = systemContext;
    
    // Pass up to the last 10 turns of conversation history
    int maxHistory = 10;
    int startIdx = (history.size() > (size_t)maxHistory) ? (int)history.size() - maxHistory : 0;
    for (size_t i = startIdx; i < history.size(); i++) {
        JsonObject msg = messages.createNestedObject();
        msg["role"] = history[i].isUser ? "user" : "assistant";
        msg["content"] = history[i].text;
    }

    (*doc)["stream"] = true;

    String jsonPayload;
    serializeJson(*doc, jsonPayload);
    delete doc; // Free heap immediately after serialization

    llm_complete_response = "";
    sse_buffer = "";
    is_parsing_tag = true;
    tag_buffer = "";
    current_api_phase = PHASE_LLM;
    
    if (persistent_client == NULL) GroqClient::init();
    
    // Seed the UI with an empty robot message that we will append to
    chatUI.addMessage("", false);

    esp_http_client_set_url(persistent_client, "https://api.groq.com/openai/v1/chat/completions");
    esp_http_client_set_method(persistent_client, HTTP_METHOD_POST);
    
    String apiKey = preferences.getString("groq_key", "");
    String authHeader = String("Bearer ") + apiKey;
    esp_http_client_set_header(persistent_client, "Authorization", authHeader.c_str());
    esp_http_client_set_header(persistent_client, "Content-Type", "application/json");
    esp_http_client_set_post_field(persistent_client, jsonPayload.c_str(), jsonPayload.length());
    
    esp_err_t err = esp_http_client_perform(persistent_client);
    int statusCode = esp_http_client_get_status_code(persistent_client);
    
    Serial.printf("[LLM] HTTP status: %d\n", statusCode);

    String answerText = "";
    if (err == ESP_OK && statusCode == 200) {
        answerText = llm_complete_response;
    } else if (statusCode == 429) {
        Serial.println("\xF0\x9F\x9A\xAB [LLM] RATE LIMIT HIT (HTTP 429)!");
        answerText = "[RATE_LIMITED]";
    } else {
        Serial.printf("\xE2\x9D\x8C [LLM] Request failed. esp_err=%s, HTTP=%d\n", esp_err_to_name(err), statusCode);
        if (sse_buffer.length() > 0) {
            Serial.println("[LLM] Error: " + sse_buffer.substring(0, 300));
        }
        answerText = "[API_ERROR]";
    }
    
    // Clean up quotes and newlines for the display
    answerText.trim();
    answerText.replace("\"", "");
    
    return answerText;
}

// =========================================================================
// --- TEXT-TO-SPEECH (RobotVoice or Groq Orpheus, via I2S_NUM_1 / MAX98357) ---
// =========================================================================

void GroqClient::initSpeakerI2S() {
    static bool speaker_initialized = false;
    if (speaker_initialized) return;

    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = 24000,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 256,
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0,
        .mclk_multiple = I2S_MCLK_MULTIPLE_256,
        .bits_per_chan = I2S_BITS_PER_CHAN_DEFAULT
    };
    
    i2s_pin_config_t pin_config = {
        .mck_io_num = I2S_PIN_NO_CHANGE,
        .bck_io_num = 40,
        .ws_io_num = 41,
        .data_out_num = 42,
        .data_in_num = I2S_PIN_NO_CHANGE
    };

    i2s_driver_install(I2S_NUM_1, &i2s_config, 0, NULL);
    i2s_set_pin(I2S_NUM_1, &pin_config);
    speaker_initialized = true;
    tts_i2s_ready = true;
}

void GroqClient::playTestBeep() {
    if (is_tts_playing) return;
    is_tts_playing = true;
    initSpeakerI2S();

    uint8_t volPercent = preferences.getUInt("vol", 100);
    float volScalar = (volPercent / 100.0f) * 4.0f;

    int sample_rate = 24000;
    int duration_ms = 30;
    int num_samples = (sample_rate * duration_ms) / 1000;
    
    int16_t* sine_buf = (int16_t*)malloc(num_samples * sizeof(int16_t));
    if (sine_buf) {
        for (int i = 0; i < num_samples; i++) {
            float t = (float)i / sample_rate;
            int16_t val = (int16_t)(sin(2 * PI * 1000 * t) * 8000); 
            
            int32_t scaled = (int32_t)(val * volScalar);
            if (scaled > 32767) scaled = 32767;
            else if (scaled < -32768) scaled = -32768;
            
            sine_buf[i] = (int16_t)scaled;
        }
        
        size_t bytes_written = 0;
        i2s_write(I2S_NUM_1, (uint8_t*)sine_buf, num_samples * sizeof(int16_t), &bytes_written, portMAX_DELAY);
        free(sine_buf);
    }
    is_tts_playing = false;
}

static uint32_t tts_samples = 0; // Expected for the whole text if Groq speaks, 0 = the robot's own voice, which knows better

void ttsPlaybackTask(void *pvParameters) {
    uint8_t volPercent = preferences.getUInt("vol", 100);
    float volScalar = (volPercent / 100.0f) * 4.0f;
    
    int16_t local_pcm[1024]; // 2048 bytes
    size_t chunk_size_bytes = 2048;
    static const float LOUD_VOICE = 3000; // Average amplitude
    float last_level = 0;
    uint32_t heard = 0; // Samples

    while (tts_is_downloading || tts_stream_count > 0) {
        bool has_data = false;
        size_t bytes_to_read = 0;
        
        if (tts_stream_mutex) {
            xSemaphoreTake(tts_stream_mutex, portMAX_DELAY);
            if (tts_stream_count >= chunk_size_bytes || (!tts_is_downloading && tts_stream_count > 0)) {
                bytes_to_read = min(chunk_size_bytes, (size_t)tts_stream_count);
                bytes_to_read = bytes_to_read & ~1; // Ensure even number of bytes (complete 16-bit samples)
                
                if (bytes_to_read > 0) {
                    uint8_t* dest = (uint8_t*)local_pcm;
                    for(size_t i = 0; i < bytes_to_read; i++) {
                        dest[i] = tts_stream_buf[tts_stream_read_ptr];
                        tts_stream_read_ptr = (tts_stream_read_ptr + 1) % TTS_STREAM_BUF_SIZE;
                    }
                    tts_stream_count -= bytes_to_read;
                    has_data = true;
                }
            }
            xSemaphoreGive(tts_stream_mutex);
        }
        
        if (has_data) {
            size_t num_samples = bytes_to_read / 2;
            uint32_t loudness = 0;
            for (size_t i = 0; i < num_samples; i++) {
                loudness += abs(local_pcm[i]);
                int32_t val = (int32_t)(local_pcm[i] * volScalar);
                if (val > 32767) val = 32767;
                else if (val < -32768) val = -32768;
                local_pcm[i] = (int16_t)val;
            }
            
            size_t bytes_written = 0;
            i2s_write(I2S_NUM_1, (uint8_t*)local_pcm, bytes_to_read, &bytes_written, portMAX_DELAY);
            GroqClient::tts_level = last_level; // The DMA buffers hold two chunks, so the one before this is heard now
            last_level = min(1.0f, loudness / (float)num_samples / LOUD_VOICE);
            uint32_t expected = tts_samples > 0 ? tts_samples : robotVoiceLength();
            if (expected > 0) GroqClient::tts_progress = min(1.0f, heard / (float)expected);
            heard += num_samples; // The same: these are heard later
        } else {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    
    i2s_zero_dma_buffer(I2S_NUM_1);
    GroqClient::tts_level = 0;
    GroqClient::is_tts_playing = false;
    vTaskDelete(NULL);
}

// --- ALARM TONE ---
static volatile bool is_ringing = false;
static TaskHandle_t ring_task = NULL;

// Two short notes every second, in the pause of the alarm vibration in loop()
static void ringTask(void *pvParameters) {
    static const float NOTES_HZ[] = {1175.0f, 1568.0f};
    static const int NOTE_SAMPLES = 24000 * 160 / 1000; // 160 ms each
    static const int FADE_SAMPLES = 24000 * 8 / 1000;   // Without a fade every note starts and ends with a click
    static const int TONE_SAMPLES = 2 * NOTE_SAMPLES;
    static const int CHUNK_SAMPLES = 480; // 20 ms, so the tone stops soon after the alarm is dismissed

    float peak = 20000.0f * preferences.getUInt("vol", 100) / 100.0f;
    int16_t* tone = (int16_t*)heap_caps_malloc(TONE_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    if (tone != nullptr) {
        for (int i = 0; i < TONE_SAMPLES; i++) {
            int n = i % NOTE_SAMPLES;
            float fade = min(1.0f, min(n, NOTE_SAMPLES - 1 - n) / (float)FADE_SAMPLES);
            tone[i] = (int16_t)(peak * fade * sinf(2.0f * (float)PI * NOTES_HZ[i / NOTE_SAMPLES] * n / 24000.0f));
        }
    }

    while (is_ringing) {
        vTaskDelay(pdMS_TO_TICKS(1000 - (millis() + 500) % 1000)); // Until half past the next second
        for (int i = 0; tone != nullptr && i < TONE_SAMPLES && is_ringing && !GroqClient::is_tts_playing; i += CHUNK_SAMPLES) {
            size_t bytes_written = 0;
            i2s_write(I2S_NUM_1, tone + i, CHUNK_SAMPLES * sizeof(int16_t), &bytes_written, portMAX_DELAY);
        }
    }
    ring_task = NULL;
    heap_caps_free(tone);
    vTaskDelete(NULL);
}

void GroqClient::startRinging() {
    initSpeakerI2S();
    is_ringing = true;
    if (ring_task != NULL) return; // Still running
    if (xTaskCreatePinnedToCore(ringTask, "Ring", 4096, NULL, 5, &ring_task, 1) != pdPASS) {
        Serial.println("ERR: No memory for the alarm tone");
    }
}

void GroqClient::stopRinging() {
    is_ringing = false;
}

// --- SPEECH ---
static const size_t TTS_MAX_CHARS = 200; // Groq accepts no more in one request

// Length of the first piece of text to speak: up to the last sentence, comma or word that fits in one request
static size_t speechPieceLength(const String& text) {
    if (text.length() <= TTS_MAX_CHARS) return text.length();

    size_t sentence = 0, comma = 0, word = 0;
    for (size_t i = 1; i <= TTS_MAX_CHARS; i++) {
        if (text[i] != ' ') continue;
        char before = text[i - 1];
        if (before == '.' || before == '!' || before == '?') sentence = i;
        else if (before == ',' || before == ';' || before == ':') comma = i;
        else word = i;
    }
    if (sentence > 0) return sentence;
    if (comma > 0) return comma;
    return word > 0 ? word : TTS_MAX_CHARS;
}

// Adds the speech for one piece of text to the stream buffer. False = failed
static bool fetchSpeech(esp_http_client_handle_t client, const String& text) {
    String safeText = text;
    safeText.replace("\\", "\\\\");
    safeText.replace("\"", "\\\"");
    safeText.replace("\n", " ");
    safeText.replace("\r", "");

    String payload = "{\"model\":\"canopylabs/orpheus-v1-english\","
                     "\"input\":\"" + safeText + "\","
                     "\"voice\":\"hannah\","
                     "\"response_format\":\"wav\"}";

    tts_bytes_received = 0; // Every piece starts with its own WAV header
    esp_http_client_set_post_field(client, payload.c_str(), payload.length());
    esp_err_t err = esp_http_client_perform(client);
    int statusCode = esp_http_client_get_status_code(client);
    Serial.printf("[TTS] %u characters, HTTP status: %d\n", (unsigned int)text.length(), statusCode);

    // Half a sample left over from a broken download would turn the next piece into noise
    xSemaphoreTake(tts_stream_mutex, portMAX_DELAY);
    if (tts_stream_count % 2 != 0) {
        tts_stream_count--;
        tts_stream_write_ptr = (tts_stream_write_ptr + TTS_STREAM_BUF_SIZE - 1) % TTS_STREAM_BUF_SIZE;
    }
    xSemaphoreGive(tts_stream_mutex);

    if (err == ESP_OK && statusCode == 200) return true;
    if (statusCode == 429) Serial.println("🚫 [TTS] RATE LIMIT HIT (HTTP 429)!");
    else Serial.printf("❌ [TTS] Request failed. esp_err=%s, HTTP=%d\n", esp_err_to_name(err), statusCode);
    return false;
}

// Groq's voice, for a robot without its own voice in flash
static void fetchAllSpeech(esp_http_client_handle_t client, const String& text) {
    current_api_phase = PHASE_TTS;
    esp_http_client_set_url(client, "https://api.groq.com/openai/v1/audio/speech");
    esp_http_client_set_method(client, HTTP_METHOD_POST);

    String authHeader = String("Bearer ") + preferences.getString("groq_key", "");
    esp_http_client_set_header(client, "Authorization", authHeader.c_str());
    esp_http_client_set_header(client, "Content-Type", "application/json");

    // The next piece downloads while the one before is still playing
    String rest = text;
    rest.trim();
    while (rest.length() > 0) {
        size_t length = speechPieceLength(rest);
        if (!fetchSpeech(client, rest.substring(0, length))) break;
        rest = rest.substring(length);
        rest.trim();
    }
}

static void queueSamples(const int16_t* samples, size_t count) {
    queueSound((const uint8_t*)samples, count * sizeof(int16_t));
}

void GroqClient::playTTS(const String& text) {
    if (text.length() == 0) return;

    initSpeakerI2S();
    Serial.println("TTS: Speaking: " + text.substring(0, 40) + "...");

    if (!tts_stream_mutex) {
        tts_stream_mutex = xSemaphoreCreateMutex();
    }

    tts_stream_buf = (uint8_t*)heap_caps_malloc(TTS_STREAM_BUF_SIZE, MALLOC_CAP_SPIRAM);
    if (!tts_stream_buf) {
        Serial.println("TTS: FATAL — cannot allocate PSRAM stream buffer!");
        return;
    }
    
    tts_stream_write_ptr = 0;
    tts_stream_read_ptr = 0;
    tts_stream_count = 0;
    tts_is_downloading = true;
    tts_progress = 0;
    tts_samples = isRobotVoiceReady() ? 0 : text.length() * 1600;
    is_tts_playing = true;

    // Start background playback task!
    if (xTaskCreatePinnedToCore(ttsPlaybackTask, "TTS_Play", 6144, NULL, 5, NULL, 1) != pdPASS) {
        Serial.println("ERR: No memory for the playback task");
        tts_is_downloading = false;
        is_tts_playing = false;
        heap_caps_free(tts_stream_buf);
        tts_stream_buf = nullptr;
        return;
    }

    if (isRobotVoiceReady()) {
        robotVoiceSpeak(text, queueSamples);
    } else {
        if (persistent_client == NULL) GroqClient::init();
        fetchAllSpeech(persistent_client, text);
    }

    tts_is_downloading = false; // Signal playback task to drain and exit

    // Block here until the playback task finishes playing the remainder of the buffer
    unsigned long tts_timeout = millis();
    while (is_tts_playing) {
        if (millis() - tts_timeout > 30000) {
            Serial.println("❌ [TTS] Playback timeout! Force-releasing.");
            is_tts_playing = false;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    heap_caps_free(tts_stream_buf);
    tts_stream_buf = nullptr;
    Serial.println("[TTS] Finished.");
}
