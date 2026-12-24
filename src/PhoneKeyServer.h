#ifndef PHONE_KEY_SERVER_H
#define PHONE_KEY_SERVER_H

#include <Arduino.h>
#include <esp_http_server.h>
#include <mutex>

// A small web page from the robot, where a phone on the same Wi-Fi can paste the
// AI key. Its address has a random part that is new every time, so only someone
// who can see the QR code on the screen can open it.
// The page is not encrypted, so run it only while the QR code is on the screen.
class PhoneKeyServer {
public:
    enum class State { WAITING, CHECKING, SAVED, REJECTED, FAILED }; // What the phone shows

    bool start(); // False = no Wi-Fi or no memory
    void stop();  // Waits for the server task: a few ms, or 2 s if a phone has gone in the middle of sending
    bool isRunning() const { return _server != nullptr; }
    const String& url() const { return _url; }

    bool takeKey(String& key); // True once for every key a phone sends. The state is CHECKING from then on
    void setState(State state);
    bool hasPhoneSeenState();

private:
    httpd_handle_t _server = nullptr;
    String _url;

    std::mutex _mutex; // The server has its own task, which shares everything below
    State _state = State::WAITING;
    bool _isStateSeen = false;
    bool _hasKey = false;
    String _key;

    static esp_err_t onGetPage(httpd_req_t* request);
    static esp_err_t onPostKey(httpd_req_t* request);
    static esp_err_t onGetState(httpd_req_t* request);
    const char* receiveKey(httpd_req_t* request);
};

#endif // PHONE_KEY_SERVER_H
