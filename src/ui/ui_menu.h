/**
 * @file ui_menu.h
 * @brief หน้าเลือกสินค้า - แตะการ์ดเพื่อใส่ตะกร้า แล้วกดชำระเงิน
 */
#pragma once

#include <lvgl.h>

#include "ui_payment.h"

/** สินค้าหนึ่งรายการในเมนู */
struct MenuItem {
    const char *name;   /**< ชื่อที่แสดงบนการ์ด ยาวได้ 2 บรรทัด */
    double      price;  /**< ราคาต่อชิ้น (บาท) รวมภาษีแล้วหรือไม่ ดู MenuConfig::vatIncluded */
};

/** ค่าตั้งของหน้าเมนู */
struct MenuConfig {
    const char     *merchantName;  /**< ชื่อร้านบนแถบบน */
    const MenuItem *items;         /**< ตารางสินค้า ต้องอยู่ตลอดอายุโปรแกรม */
    int             count;         /**< จำนวนสินค้า (สูงสุด UI_MENU_MAX_ITEMS) */
    double          vatRate;       /**< อัตราภาษีที่จะแสดงในใบเสร็จ ใส่ 0 ถ้าไม่แสดง */
    bool            vatIncluded;   /**< true = ราคาในเมนูรวมภาษีแล้ว (ปกติของร้านไทย) */
};

/** จำนวนสินค้าสูงสุดที่รองรับ - เพิ่มได้ แต่กินแรมตามจำนวน */
#define UI_MENU_MAX_ITEMS 24

/** เรียกเมื่อกดชำระเงิน พร้อมออเดอร์ที่สรุปจากตะกร้าแล้ว */
using MenuCheckoutCb = void (*)(const PaymentOrder &order);

/**
 * @brief สร้างหน้าเมนูและแสดงทันที เรียกครั้งเดียวตอนบูต
 *
 * ต้องเรียกหลัง lvgl_port_init() และอยู่ใน lvgl_port_lock()/unlock()
 * ถ้าเรียกจากนอก LVGL task
 */
void ui_menu_create(const MenuConfig &config, MenuCheckoutCb onCheckout);

/**
 * @brief สลับกลับมาหน้าเมนูและเริ่มบิลใหม่ (ล้างตะกร้าเสมอ)
 *
 * ล้างทุกกรณีไม่ว่าจะจ่ายเสร็จ ยกเลิก หรือ QR หมดอายุ เพราะเป็นเครื่องหน้าร้าน
 * ถ้าเหลือของค้างไว้ ลูกค้าคนถัดไปจะเผลอจ่ายรวมกับบิลของคนก่อน
 */
void ui_menu_show();

/** อัปเดตชิปสถานะการเชื่อมต่อบนแถบบนของหน้าเมนู */
void ui_menu_set_link(bool wifi, bool broker, bool readerOnline);
