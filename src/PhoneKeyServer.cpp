#include "PhoneKeyServer.h"
#include <WiFi.h>

static const size_t MIN_KEY_LENGTH = 20;
static const size_t MAX_KEY_LENGTH = 100;
static const int TOKEN_LENGTH = 20; // 100 random bits

// The robot answers every request except the page itself with one of the words in TEXT
static const char PAGE[] = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="referrer" content="no-referrer">
<link rel="icon" href="data:,">
<title>Robot AI key</title>
<style>
body{font:18px/1.5 system-ui,sans-serif;max-width:30em;margin:0 auto;padding:20px;background:#0b1016;color:#fff}
h1{font-size:26px;margin:0 0 12px}
a{color:#7cc4ff}
label{display:block;margin:20px 0 6px;font-weight:600}
textarea{box-sizing:border-box;width:100%;padding:12px;font:18px/1.4 monospace;border:2px solid #7d8896;border-radius:10px;background:#18202a;color:#fff}
button{width:100%;min-height:56px;margin-top:14px;font:600 20px system-ui,sans-serif;border:0;border-radius:10px;background:#1769c2;color:#fff}
button:disabled{background:#4a5561}
#message{min-height:3em;margin-top:18px;font-weight:600}
.saved{color:#5fe08a}
.rejected,.failed,.invalid,.lost{color:#ffd34d}
</style>
</head>
<body>
<h1>Give your robot its AI key</h1>
<div id="steps">
Copy your key from <a href="https://console.groq.com/keys" target="_blank" rel="noreferrer">console.groq.com/keys</a>, come back here and paste it.
<form id="form">
<label for="key">AI key</label>
<textarea id="key" rows="3" autocomplete="off" autocapitalize="none" autocorrect="off" spellcheck="false" placeholder="gsk_..."></textarea>
<button id="send">Send to the robot</button>
</form>
</div>
<div id="message" role="status"></div>
<script>
const TEXT={
waiting:'',
checking:'The robot is checking the key with Groq...',
saved:'Done! The robot has saved your key. You can close this page.',
rejected:'Groq rejected this key. Copy it again, then send it once more.',
failed:'The robot could not check the key with Groq. Please send it again.',
invalid:'That does not look like a whole key. It starts with gsk_ and has no spaces.',
lost:'I cannot reach the robot. Is this phone on the same Wi-Fi? If it is, scan the code on the robot again.'};
const $=id=>document.getElementById(id),page=location.pathname;
let misses=0;
function show(word){
if(!TEXT.hasOwnProperty(word))word='lost';
$('message').textContent=TEXT[word];
$('message').className=word;
$('send').disabled=word=='checking';
$('steps').hidden=word=='saved';
if(word=='checking')setTimeout(poll,1000);
}
async function ask(path,options){
const answer=await fetch(path,options);
return answer.ok?answer.text():'lost';
}
async function poll(){
try{const word=await ask(page+'/state');misses=0;show(word)}
catch(e){if(++misses<8)setTimeout(poll,1000);else show('lost')}
}
$('form').onsubmit=async e=>{
e.preventDefault();
$('send').disabled=true;
misses=0;
try{show(await ask(page,{method:'POST',body:$('key').value.trim()}))}
catch(e){show('lost')}
};
</script>
</body>
</html>
)HTML";

static const char* stateWord(PhoneKeyServer::State state) {
    switch (state) {
        case PhoneKeyServer::State::CHECKING: return "checking";
        case PhoneKeyServer::State::SAVED:    return "saved";
        case PhoneKeyServer::State::REJECTED: return "rejected";
        case PhoneKeyServer::State::FAILED:   return "failed";
        default:                              return "waiting";
    }
}

static String randomToken() {
    static const char SYMBOLS[] = "abcdefghijkmnpqrstuvwxyz23456789"; // 32
    String token = "";
    for (int i = 0; i < TOKEN_LENGTH; i++) token += SYMBOLS[esp_random() & 31]; // Truly random while Wi-Fi is on
    return token;
}

static esp_err_t answer(httpd_req_t* request, const char* type, const char* text) {
    httpd_resp_set_type(request, type);
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, text, HTTPD_RESP_USE_STRLEN);
}

// ================= CALLED FROM loop() =================

bool PhoneKeyServer::start() {
    stop();
    if (WiFi.status() != WL_CONNECTED) return false;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.task_priority = 2; // Like the other background tasks
    config.core_id = 1;
    config.max_open_sockets = 4; // The server needs 3 more for itself, and the robot has 10
    config.lru_purge_enable = true; // Browsers keep connections open that they do not use
    config.recv_wait_timeout = 1; // stop() may have to wait for this twice
    config.send_wait_timeout = 1;
    // If there is no memory for the server's task, httpd_start() of ESP-IDF 4.4 fails without closing its port,
    // and could never start again. So make sure that there is
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 3 * config.stack_size) return false;
    if (httpd_start(&_server, &config) != ESP_OK) {
        _server = nullptr;
        return false;
    }

    String path = "/" + randomToken();
    String statePath = path + "/state";
    httpd_uri_t page = {path.c_str(), HTTP_GET, onGetPage, this};
    httpd_uri_t key = {path.c_str(), HTTP_POST, onPostKey, this};
    httpd_uri_t state = {statePath.c_str(), HTTP_GET, onGetState, this};
    httpd_register_uri_handler(_server, &page); // Copies the path
    httpd_register_uri_handler(_server, &key);
    httpd_register_uri_handler(_server, &state);

    _url = "http://" + WiFi.localIP().toString() + path;
    setState(State::WAITING);
    Serial.println("Phone page opened");
    return true;
}

void PhoneKeyServer::stop() {
    if (_server == nullptr) return;
    httpd_stop(_server); // From here on no other task uses this object
    _server = nullptr;
    _url = "";
    _key = "";
    _hasKey = false;
    Serial.println("Phone page closed");
}

bool PhoneKeyServer::takeKey(String& key) {
    std::lock_guard<std::mutex> lock(_mutex);
    if (!_hasKey) return false;
    key = _key;
    _key = "";
    _hasKey = false;
    return true;
}

void PhoneKeyServer::setState(State state) {
    std::lock_guard<std::mutex> lock(_mutex);
    _state = state;
    _isStateSeen = false;
}

bool PhoneKeyServer::hasPhoneSeenState() {
    std::lock_guard<std::mutex> lock(_mutex);
    return _isStateSeen;
}

// ================= CALLED FROM THE SERVER TASK =================

esp_err_t PhoneKeyServer::onGetPage(httpd_req_t* request) {
    return answer(request, "text/html; charset=utf-8", PAGE);
}

esp_err_t PhoneKeyServer::onGetState(httpd_req_t* request) {
    PhoneKeyServer* self = (PhoneKeyServer*)request->user_ctx;
    State state;
    {
        std::lock_guard<std::mutex> lock(self->_mutex);
        state = self->_state;
    }
    esp_err_t result = answer(request, "text/plain", stateWord(state));

    std::lock_guard<std::mutex> lock(self->_mutex);
    if (result == ESP_OK && self->_state == state) self->_isStateSeen = true;
    return result;
}

esp_err_t PhoneKeyServer::onPostKey(httpd_req_t* request) {
    PhoneKeyServer* self = (PhoneKeyServer*)request->user_ctx;
    const char* word = self->receiveKey(request);
    if (word == nullptr) return ESP_FAIL; // Closes the connection
    return answer(request, "text/plain", word);
}

// Returns the word for the phone, or nullptr if the connection failed
const char* PhoneKeyServer::receiveKey(httpd_req_t* request) {
    char text[MAX_KEY_LENGTH + 1];
    size_t length = request->content_len;
    if (length > MAX_KEY_LENGTH) return "invalid";
    for (size_t received = 0; received < length;) {
        int count = httpd_req_recv(request, text + received, length - received);
        if (count <= 0) return nullptr;
        received += count;
    }
    text[length] = 0;

    // The key becomes part of an HTTP header, so a line break in it must never get through
    if (length < MIN_KEY_LENGTH) return "invalid";
    for (size_t i = 0; i < length; i++) {
        if (!isAlphaNumeric(text[i]) && text[i] != '_' && text[i] != '-') return "invalid";
    }

    std::lock_guard<std::mutex> lock(_mutex);
    if (_state != State::CHECKING && _state != State::SAVED) { // Otherwise it was sent twice
        _key = text;
        _hasKey = true;
        _state = State::CHECKING;
        _isStateSeen = false;
    }
    return stateWord(_state);
}
