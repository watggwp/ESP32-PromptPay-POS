/**
 * @file payment_client.h
 * @brief ตัวรับแจ้งเงินเข้าผ่าน MQTT จากระบบ ReadMailForQR
 *
 * เส้นทางของข้อมูล:
 *   เมล SCB -> main.js (IMAP IDLE) -> MQTT topic "payment/scb" -> ตู้นี้
 *
 * รูปแบบ payload ที่ main.js ส่งมา (QoS 1, retain: false):
 * @code
 *   { "id": "<message-id>", "amount": 1230.50, "amountText": "1,230.50",
 *     "uid": 123, "mailDate": "2026-08-11T...", "source": "scb-email" }
 * @endcode
 */
#pragma once

#include <stdint.h>

namespace payment_client {

/** รายการเงินเข้าหนึ่งรายการ */
struct Payment {
    char    id[128];      /**< message-id ของเมล ใช้กันนับซ้ำ */
    int32_t satang;       /**< ยอดเงินหน่วยสตางค์ (จำนวนเต็ม) */
    char    amountText[24];
};

/** สถานะการเชื่อมต่อของตู้ */
struct Link {
    bool wifi;            /**< ต่อ WiFi ได้แล้ว */
    bool broker;          /**< ต่อ MQTT broker ได้แล้ว */
    bool readerOnline;    /**< ตัวอ่านเมล (main.js) ยังมีชีวิตอยู่ จาก topic status */

    /** พร้อมรับเงินจริงก็ต่อเมื่อครบทั้งสามชั้น */
    bool ready() const { return wifi && broker && readerOnline; }
};

/** เรียกเมื่อมีเงินเข้ารายการใหม่ (ผ่านการกรองรายการซ้ำแล้ว) */
using PaymentHandler = void (*)(const Payment &payment);

/** เรียกเมื่อสถานะการเชื่อมต่อเปลี่ยน */
using LinkHandler = void (*)(const Link &link);

/**
 * @brief เริ่มต่อ WiFi และ MQTT
 *
 * ไม่บล็อกรอ - จะทยอยต่อให้เองใน loop()
 */
void begin(PaymentHandler onPayment, LinkHandler onLink);

/** ต้องเรียกถี่ ๆ จาก loop() ของ Arduino เพื่อให้ MQTT ทำงานและต่อใหม่อัตโนมัติ */
void loop();

/** สถานะการเชื่อมต่อล่าสุด */
const Link &link();

}  // namespace payment_client
