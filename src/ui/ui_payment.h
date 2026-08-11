/**
 * @file ui_payment.h
 * @brief หน้าจอชำระเงินด้วย QR พร้อมเพย์
 *
 * หน้าจอถูกสร้างครั้งเดียวตอนบูตด้วย ui_payment_init() แล้วใช้ซ้ำทุกบิล
 * ผ่าน ui_payment_start() ไม่ได้สร้าง/ทำลายวิดเจ็ตใหม่ทุกครั้ง จึงสลับหน้าได้ทันที
 */
#pragma once

#include <lvgl.h>

#include "pay/promptpay.h"

/** ค่าคงที่ของเครื่อง - ตั้งครั้งเดียวตอนบูต ไม่เปลี่ยนรายบิล */
struct TerminalConfig {
    const char       *merchantName;   /**< ชื่อร้านบนแถบบน */
    const char       *merchantLegal;  /**< ชื่อบัญชีที่แสดงใต้ QR */
    const char       *promptpayId;    /**< เลขพร้อมเพย์ปลายทาง */
    promptpay::Target promptpayType;  /**< ประเภทของเลขพร้อมเพย์ */
    uint32_t          expirySec;      /**< อายุของ QR เป็นวินาที */
    int32_t           satangMin;      /**< เศษสตางค์อ้างอิงต่ำสุด (ให้ตรงกับ .env) */
    int32_t           satangMax;      /**< เศษสตางค์อ้างอิงสูงสุด */
};

/** รายการที่จะเก็บเงิน - เปลี่ยนทุกครั้งที่ขาย */
struct PaymentOrder {
    const char *orderNo;     /**< เลขที่ออเดอร์ */
    int         itemCount;   /**< จำนวนชิ้นรวม */
    double      subtotal;    /**< ยอดสินค้าก่อนส่วนลด */
    double      discount;    /**< ส่วนลด (ค่าบวก) ใส่ 0 ถ้าไม่มี แถวจะถูกซ่อนให้ */
    double      vatRate;     /**< อัตราภาษี เช่น 0.07 ใส่ 0 ถ้าไม่คิดภาษี */

    /**
     * true  = ราคาสินค้ารวมภาษีแล้ว (ปกติของร้านค้าปลีกไทย) ยอดเก็บ = subtotal - discount
     * false = ราคายังไม่รวมภาษี ยอดเก็บ = (subtotal - discount) x (1 + vatRate)
     */
    bool vatIncluded;

    /** ยอดหลังหักส่วนลด */
    double net() const { return subtotal - discount; }

    /** ภาษีมูลค่าเพิ่ม (ถ้ารวมในราคาแล้ว คือส่วนที่ถอดออกมาจากยอด) */
    double vat() const
    {
        return vatIncluded ? net() - net() / (1.0 + vatRate) : net() * vatRate;
    }

    /** ยอดที่ต้องเก็บจริง ก่อนบวกเศษสตางค์อ้างอิง */
    double baseTotal() const { return vatIncluded ? net() : net() + vat(); }

    /** ยอดฐานหน่วยสตางค์ */
    int32_t baseSatang() const { return promptpay::toSatang(baseTotal()); }
};

/**
 * @brief เรียกเมื่อออกจากหน้าชำระเงิน
 *
 * @param paid true = เก็บเงินได้แล้ว, false = ยกเลิกหรือหมดอายุ
 *
 * @note ส่งผลลัพธ์มาตรง ๆ แทนที่จะให้ผู้เรียกไปเดาจากสถานะ เพราะ "ไม่ได้กำลังรอ"
 *       ไม่ได้แปลว่าได้เงินแล้ว - QR ที่หมดอายุก็ไม่ได้กำลังรอเหมือนกัน
 */
using PaymentExitCb = void (*)(bool paid);

/**
 * @brief สร้างหน้าจอชำระเงิน (ยังไม่แสดง) เรียกครั้งเดียวตอนบูต
 *
 * ต้องเรียกหลัง lvgl_port_init() และอยู่ใน lvgl_port_lock()/unlock()
 * ถ้าเรียกจากนอก LVGL task
 */
void ui_payment_init(const TerminalConfig &config, PaymentExitCb onExit);

/**
 * @brief เริ่มบิลใหม่แล้วสลับมาแสดงหน้าชำระเงิน
 *
 * สุ่มเศษสตางค์อ้างอิงใหม่ สร้าง QR ใหม่ และเริ่มนับถอยหลังใหม่ทุกครั้ง
 */
void ui_payment_start(const PaymentOrder &order);

/**
 * @brief แจ้งว่าได้รับเงินแล้ว - หยุดนับถอยหลังและเปิดหน้าจอ "ชำระสำเร็จ"
 *
 * @param referenceNo เลขอ้างอิง ใส่ nullptr เพื่อให้สร้างเลขภายในเครื่องให้
 */
void ui_payment_mark_paid(const char *referenceNo);

/**
 * @brief ยอดที่หน้าจอนี้กำลังรออยู่ หน่วยสตางค์
 *
 * ยอดนี้คือ "ยอดฐาน + เศษสตางค์อ้างอิง" ซึ่งทำหน้าที่เป็นตัวระบุออเดอร์
 */
int32_t ui_payment_expected_satang();

/** true เมื่อยังรอเงินอยู่ (ยังไม่จ่าย ยังไม่หมดอายุ และหน้าชำระเงินกำลังแสดงอยู่) */
bool ui_payment_is_waiting();

/**
 * @brief รับเงินเข้าหนึ่งรายการ ให้หน้าจอตัดสินเองว่าตรงกับที่รออยู่หรือไม่
 *
 * รวมการเทียบยอดกับการอัปเดตหน้าจอไว้ในที่เดียว ผู้เรียกจึงล็อก LVGL รอบเดียวพอ
 * และไม่มีจังหวะที่ยอดเปลี่ยนระหว่างเทียบกับตอนสั่งแสดงผล
 *
 * ถ้ายอดไม่ตรง จะขึ้นแถบเตือนให้พนักงานเห็น แทนที่จะเงียบหายไป
 *
 * @return true ถ้ายอดตรงและบันทึกเป็นชำระสำเร็จแล้ว
 */
bool ui_payment_submit(int32_t satang, const char *referenceNo);

/** อัปเดตชิปสถานะการเชื่อมต่อบนแถบบนของหน้าชำระเงิน */
void ui_payment_set_link(bool wifi, bool broker, bool readerOnline);
