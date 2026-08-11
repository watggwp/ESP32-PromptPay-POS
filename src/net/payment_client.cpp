#include "payment_client.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <math.h>
#include <string.h>

#include "app_config.h"

namespace payment_client {
namespace {

WiFiClient   g_net;
PubSubClient g_mqtt(g_net);

PaymentHandler g_onPayment = nullptr;
LinkHandler    g_onLink    = nullptr;
Link           g_link      = {false, false, false};

uint32_t g_nextWifiTry = 0;
uint32_t g_nextMqttTry = 0;

/* --------------------------------------------------------------------------
 *  กันนับซ้ำ
 *
 *  MQTT QoS 1 เป็น at-least-once ข้อความเดิมถูกส่งซ้ำได้ และ main.js เองก็
 *  ปล่อยเมลไว้เป็น UNSEEN เมื่อ publish ไม่สำเร็จ แล้วค่อยส่งใหม่รอบหน้า
 *  ถ้าไม่กรอง ตู้จะนับเงินก้อนเดิมเป็นสองรายการ
 *
 *  เก็บเป็น hash 32 บิตแบบวงกลม เพื่อไม่ให้กิน RAM เพิ่มตามเวลา
 *  (ตรงกับ seenPayments ใน server.js)
 * -------------------------------------------------------------------------- */
constexpr size_t SEEN_CAPACITY = 32;
uint32_t g_seen[SEEN_CAPACITY] = {};
size_t   g_seenNext = 0;

/** FNV-1a 32 บิต */
uint32_t hashId(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s != '\0'; ++s) {
        h ^= static_cast<uint8_t>(*s);
        h *= 16777619u;
    }
    return h;
}

/** คืน true ถ้าเคยเห็น id นี้แล้ว - ถ้ายังไม่เคย จะจดจำไว้ให้ด้วย */
bool seenBefore(const char *id)
{
    const uint32_t h = hashId(id);
    for (size_t i = 0; i < SEEN_CAPACITY; ++i) {
        if (g_seen[i] == h) {
            return true;
        }
    }
    g_seen[g_seenNext] = h;
    g_seenNext = (g_seenNext + 1) % SEEN_CAPACITY;
    return false;
}

void notifyLink()
{
    if (g_onLink != nullptr) {
        g_onLink(g_link);
    }
}

void handleStatusMessage(const uint8_t *payload, unsigned int len)
{
    const bool online = (len == 6) && (memcmp(payload, "online", 6) == 0);
    if (online == g_link.readerOnline) {
        return;
    }
    g_link.readerOnline = online;
    Serial.printf("[MQTT] ตัวอ่านเมล: %s\n", online ? "online" : "offline");
    notifyLink();
}

void handlePaymentMessage(const uint8_t *payload, unsigned int len)
{
    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, payload, len);
    if (err) {
        Serial.printf("[MQTT] payload ไม่ใช่ JSON: %s\n", err.c_str());
        return;
    }

    /* main.js ตั้ง id เป็น messageId เสมอ แต่กันไว้เผื่อไม่มี */
    char id[sizeof(Payment::id)];
    const char *rawId = doc["id"].is<const char *>() ? doc["id"].as<const char *>() : nullptr;
    if (rawId != nullptr && rawId[0] != '\0') {
        snprintf(id, sizeof(id), "%s", rawId);
    } else {
        snprintf(id, sizeof(id), "uid-%ld", doc["uid"].as<long>());
    }

    if (seenBefore(id)) {
        Serial.printf("[MQTT] ข้ามรายการซ้ำ: %s\n", id);
        return;
    }

    if (!doc["amount"].is<double>() && !doc["amount"].is<long>()) {
        Serial.println("[MQTT] ไม่มีฟิลด์ amount");
        return;
    }

    Payment p{};
    snprintf(p.id, sizeof(p.id), "%s", id);
    /* คิดเป็นสตางค์แบบจำนวนเต็ม วิธีเดียวกับ server.js เพื่อให้จับคู่ยอดตรงกันเป๊ะ */
    p.satang = static_cast<int32_t>(llround(doc["amount"].as<double>() * 100.0));
    snprintf(p.amountText, sizeof(p.amountText), "%s",
             doc["amountText"].is<const char *>() ? doc["amountText"].as<const char *>() : "");

    Serial.printf("[MQTT] เงินเข้า %d สตางค์ (id=%s)\n", static_cast<int>(p.satang), p.id);

    if (g_onPayment != nullptr) {
        g_onPayment(p);
    }
}

void onMqttMessage(char *topic, uint8_t *payload, unsigned int len)
{
    if (strcmp(topic, MQTT_TOPIC_STATUS) == 0) {
        handleStatusMessage(payload, len);
    } else if (strcmp(topic, MQTT_TOPIC_PAYMENT) == 0) {
        handlePaymentMessage(payload, len);
    }
}

void connectMqtt()
{
    Serial.printf("[MQTT] กำลังต่อ %s:%d ...\n", MQTT_HOST, MQTT_PORT);

    if (!g_mqtt.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASS)) {
        Serial.printf("[MQTT] ต่อไม่สำเร็จ (rc=%d) จะลองใหม่\n", g_mqtt.state());
        return;
    }

    /* QoS 1 ทั้งคู่ ให้ตรงกับฝั่ง server.js
     * topic status เป็น retained ดังนั้นจะได้สถานะตัวอ่านเมลกลับมาทันทีที่ subscribe */
    g_mqtt.subscribe(MQTT_TOPIC_PAYMENT, 1);
    g_mqtt.subscribe(MQTT_TOPIC_STATUS, 1);

    g_link.broker = true;
    Serial.printf("[MQTT] ต่อแล้ว subscribe: %s, %s\n", MQTT_TOPIC_PAYMENT, MQTT_TOPIC_STATUS);
    notifyLink();
}

}  // namespace

void begin(PaymentHandler onPayment, LinkHandler onLink)
{
    g_onPayment = onPayment;
    g_onLink    = onLink;

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);   /* ปิด power save ให้ MQTT ไม่หน่วง */
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.printf("[WiFi] กำลังต่อ \"%s\" ...\n", WIFI_SSID);

    g_mqtt.setServer(MQTT_HOST, MQTT_PORT);
    g_mqtt.setCallback(onMqttMessage);
    /* ค่า default 256 ไบต์อาจไม่พอ เพราะ message-id ของ Gmail ยาวได้ */
    g_mqtt.setBufferSize(1024);
    g_mqtt.setKeepAlive(30);
    g_mqtt.setSocketTimeout(5);   /* อย่าให้ค้างนานตอน broker ล่ม */
}

void loop()
{
    const uint32_t now = millis();

    /* ---- ชั้นที่ 1: WiFi ---- */
    if (WiFi.status() != WL_CONNECTED) {
        if (g_link.wifi) {
            g_link.wifi = g_link.broker = g_link.readerOnline = false;
            Serial.println("[WiFi] หลุด");
            notifyLink();
        }
        /* เทียบแบบมีเครื่องหมาย เพื่อให้ยังทำงานถูกตอน millis() วนกลับ */
        if (static_cast<int32_t>(now - g_nextWifiTry) >= 0) {
            g_nextWifiTry = now + WIFI_RETRY_MS;
            WiFi.disconnect();
            WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        }
        return;
    }

    if (!g_link.wifi) {
        g_link.wifi = true;
        Serial.printf("[WiFi] ต่อแล้ว IP=%s\n", WiFi.localIP().toString().c_str());
        notifyLink();
    }

    /* ---- ชั้นที่ 2: MQTT broker ---- */
    if (!g_mqtt.connected()) {
        if (g_link.broker) {
            g_link.broker = g_link.readerOnline = false;
            Serial.println("[MQTT] หลุด");
            notifyLink();
        }
        if (static_cast<int32_t>(now - g_nextMqttTry) >= 0) {
            g_nextMqttTry = now + MQTT_RETRY_MS;
            connectMqtt();
        }
        return;
    }

    g_mqtt.loop();
}

const Link &link()
{
    return g_link;
}

}  // namespace payment_client
