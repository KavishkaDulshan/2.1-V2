#ifndef WIFI_SETUP_UI_H
#define WIFI_SETUP_UI_H

#include "KeyboardPage.h"

// Wi-Fi setup: scan, pick a network, type the password, connect.
// Nothing here blocks, so loop() keeps running.
class WifiSetupUI : public KeyboardPage {
public:
    // True while scanning or joining. The main loop must not start its own
    // reconnect during this time, because it would abort the operation.
    bool isBusy() const { return _state == State::SCANNING || _state == State::CONNECTING; }

    // Set once the robot has actually connected with the entered credentials
    bool hasNewCredentials() const { return _hasNewCredentials; }
    String getSsid() const { return _ssid; }
    String getPassword() const { return _password; }
    void clearCredentials();

private:
    enum class State { CLOSED, SCANNING, LIST, ENTER_SSID, ENTER_PASSWORD, CONNECTING, CONNECTED, FAILED };
    enum class JoinStep { PREPARE, WAIT_DISCONNECT, JOINING };

    struct Network {
        String ssid;
        int32_t rssi;
        bool secured;
    };

    State _state = State::CLOSED;
    bool _hasNewCredentials = false;
    bool _isOnline = false;

    // Scan
    std::vector<Network> _networks;
    int _page = 0;
    bool _scanRunning = false;
    bool _scanFailed = false;
    int _scanAttempts = 0;
    unsigned long _scanTimer = 0;

    // Entered credentials
    String _ssid;
    String _password;
    bool _isManualSsid = false; // SSID was typed in, so we do not know if it is secured
    bool _isSecured = true;

    // Join
    JoinStep _joinStep = JoinStep::PREPARE;
    unsigned long _joinTimer = 0;
    String _failReason;

    void onOpen() override;
    void onUpdate() override;
    void onBack() override;
    void onSubmit() override;
    void onPageTap(int16_t x, int16_t y) override;
    void onPageDraw() override;

    void setState(State state);
    void enterSsid();
    void enterPassword();

    void startScan();
    void updateScan();
    void collectScanResults(int count);

    void startJoin();
    void updateJoin();
    void failJoin(const String& reason);

    int pageCount() const;
    void handleListTap(int16_t x, int16_t y);
    void drawList();
    void drawSignal(int x, int y, int32_t rssi);
};

#endif // WIFI_SETUP_UI_H
