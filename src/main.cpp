/**
 * @file main.cpp
 * @brief ตู้ขายสินค้า - เลือกเมนู แล้วจ่ายด้วย QR พร้อมเพย์ รับเงินเข้าอัตโนมัติ
 *
 * บอร์ด: Waveshare ESP32-S3-Touch-LCD-4.3B (800x480, ST7262 RGB, GT911, CH422G)
 * ขาและไทม์มิ่งทั้งหมดมาจากพรีเซ็ตในไลบรารี ESP32_Display_Panel ผ่านแฟล็ก
 * -DBOARD_WAVESHARE_ESP32_S3_TOUCH_LCD_4_3_B ใน platformio.ini
 *
 * ลำดับการใช้งาน:
 *   หน้าเมนู -> แตะสินค้าใส่ตะกร้า -> กดชำระเงิน -> หน้า QR -> ลูกค้าสแกนจ่าย
 *   -> ธนาคารส่งเมล -> ReadMailForQR/main.js publish MQTT -> ตู้เห็นยอดตรง
 *   -> ขึ้น "ชำระเงินสำเร็จ" -> กลับหน้าเมนู
 *
 * เมลของธนาคารไม่มีเลขออเดอร์มาด้วย ระบบจึงใช้ "ยอดเงิน" เป็นตัวระบุออเดอร์
 * โดยบวกเศษสตางค์สุ่มเข้าไป (ดู SATANG_MIN/MAX ใน net/app_config.h)
 */

#include <Arduino.h>
#include <esp_display_panel.hpp>
#include <lvgl.h>

#include "lvgl_v8_port.h"
#include "net/app_config.h"
#include "net/payment_client.h"
#include "ui/ui_menu.h"
#include "ui/ui_payment.h"

using namespace esp_panel::drivers;
using namespace esp_panel::board;

/* ========================================================================== */
/*  เมนูสินค้า - แก้ชื่อกับราคาตรงนี้                                           */
/* ========================================================================== */
/**
 * @note ราคาเป็นบาท ใส่ทศนิยมได้ เช่น 45.50
 *       เพิ่ม/ลดรายการได้ตามใจ สูงสุด UI_MENU_MAX_ITEMS (24) รายการ
 *       ถ้าเกินสามแถว หน้าเมนูจะเลื่อนดูได้
 */
static const MenuItem kMenu[] = {
    {"ลาเต้เย็น",       1.00},
    {"อเมริกาโน่เย็น",  2.00},
    {"มอคค่าเย็น",      3.00},
    {"คาปูชิโน่ร้อน",   4.00},
    {"ชาเขียวนม",       5.00},
    {"ชาไทยเย็น",      6.00},
    {"โกโก้เย็น",       7.00},
    {"น้ำส้มคั้นสด",    8.00},
    {"น้ำเปล่า",        9.00},
    {"เค้กช็อกโกแลต",   10.00},
    {"ครัวซองต์",       11.00},
    {"คุกกี้ 3 ชิ้น",   12.00},
};
static const int kMenuCount = sizeof(kMenu) / sizeof(kMenu[0]);

/* ========================================================================== */
/*  ค่าคงที่ของเครื่อง                                                          */
/* ========================================================================== */
static const TerminalConfig kTerminal = {
    "SYNTECH minimart",            // merchantName  - ชื่อร้านบนแถบบน
    "SYNTECH COFFEE CO., LTD.",   // merchantLegal - ชื่อบัญชีใต้ QR
    PROMPTPAY_ID,                 // promptpayId   - จาก app_config.h
    promptpay::Target::Mobile,    // promptpayType
    ORDER_EXPIRY_SEC,             // expirySec
    SATANG_MIN,                   // satangMin     - ต้องตรงกับ .env ฝั่งเซิร์ฟเวอร์
    SATANG_MAX,                   // satangMax
};

static const MenuConfig kMenuConfig = {
    "SYNTECH minimart",   // merchantName
    kMenu,               // items
    kMenuCount,          // count
    0.07,                // vatRate     - แสดงภาษี 7% ในใบเสร็จ ใส่ 0 ถ้าไม่ต้องแสดง
    true,                // vatIncluded - ราคาในเมนูรวมภาษีแล้ว (ปกติของร้านค้าปลีกไทย)
};

/* ========================================================================== */
/*  เชื่อมหน้าเมนูกับหน้าชำระเงิน                                               */
/* ========================================================================== */

/** กดชำระเงินบนหน้าเมนู */
void onCheckout(const PaymentOrder &order)
{
    Serial.printf("บิล %s: %d ชิ้น ยอด %.2f บาท\n",
                  order.orderNo, order.itemCount, order.baseTotal());
    ui_payment_start(order);
}

/**
 * ออกจากหน้าชำระเงิน
 *
 * @param paid true = เก็บเงินได้แล้ว, false = ยกเลิกหรือ QR หมดอายุ
 *
 * กลับหน้าเมนูพร้อมตะกร้าว่างเสมอ ไม่ว่าจะจบด้วยเหตุใด เพื่อให้ลูกค้าคนถัดไป
 * เริ่มจากศูนย์ ไม่เผลอจ่ายรวมกับของที่ค้างจากบิลก่อน
 */
void onPaymentExit(bool paid)
{
    Serial.println(paid ? "ปิดบิลเรียบร้อย" : "บิลถูกยกเลิก - ล้างตะกร้า");
    ui_menu_show();
}

/* ========================================================================== */
/*  สะพานจากเครือข่ายเข้าหน้าจอ                                                */
/* ========================================================================== */
/**
 * @note ทั้งสองฟังก์ชันนี้ถูกเรียกจาก loop() ซึ่งเป็นคนละ task กับ LVGL
 *       จึงต้องล็อกก่อนแตะวิดเจ็ตทุกครั้ง ไม่งั้นจอจะรวนหรือ crash
 */

void onPaymentReceived(const payment_client::Payment &payment)
{
    /**
     * เทียบยอดและอัปเดตหน้าจอในล็อกเดียวกัน
     * ถ้าอ่านยอดที่รออยู่ก่อนแล้วค่อยล็อก อาจมีจังหวะที่ผู้ใช้กด "สร้าง QR ใหม่"
     * คั่นกลางพอดี แล้วเงินก้อนนี้จะถูกนับให้ออเดอร์ผิดใบ
     */
    lvgl_port_lock(-1);
    const bool matched = ui_payment_submit(payment.satang, payment.id);
    lvgl_port_unlock();

    if (matched) {
        Serial.printf("ชำระสำเร็จ! %s บาท\n", payment.amountText);
    }
}

void onLinkChanged(const payment_client::Link &link)
{
    lvgl_port_lock(-1);
    ui_menu_set_link(link.wifi, link.broker, link.readerOnline);
    ui_payment_set_link(link.wifi, link.broker, link.readerOnline);
    lvgl_port_unlock();
}

/* -------------------------------------------------------------------------- */

void setup()
{
    Serial.begin(115200);
    Serial.println("\n=== เริ่มต้นระบบชำระเงิน ===");

    /* ---- 1. เปิดจอ ทัช และแบ็คไลต์ ---- */
    Serial.println("กำลังเริ่มต้นบอร์ด...");
    Board *board = new Board();
    board->init();

#if LVGL_PORT_AVOID_TEARING_MODE
    /**
     * โหมดกันภาพฉีก (tearing) ปิดไว้เป็นค่าเริ่มต้นตามที่ผู้ผลิตแนะนำสำหรับ Arduino
     * ถ้าอยากให้แอนิเมชันลื่นไร้รอยฉีก ให้แก้ LVGL_PORT_AVOID_TEARING_MODE
     * ใน src/lvgl_v8_port.h เป็น 3 (double buffer + direct mode)
     * โหมดนี้กินแบนด์วิดท์ PSRAM มากขึ้น จึงต้องใช้ bounce buffer ช่วย
     */
    auto lcd = board->getLCD();
    lcd->configFrameBufferNumber(LVGL_PORT_DISP_BUFFER_NUM);
#if ESP_PANEL_DRIVERS_BUS_ENABLE_RGB && CONFIG_IDF_TARGET_ESP32S3
    auto lcd_bus = lcd->getBus();
    if (lcd_bus->getBasicAttributes().type == ESP_PANEL_BUS_TYPE_RGB) {
        static_cast<BusRGB *>(lcd_bus)->configRGB_BounceBufferSize(lcd->getFrameWidth() * 10);
    }
#endif
#endif

    if (!board->begin()) {
        Serial.println("เริ่มต้นบอร์ดไม่สำเร็จ - ตรวจสอบสายจอและการจ่ายไฟ");
        while (true) {
            delay(1000);
        }
    }

    /* ---- 2. เชื่อม LVGL เข้ากับจอและทัช ---- */
    Serial.println("กำลังเริ่มต้น LVGL...");
    if (!lvgl_port_init(board->getLCD(), board->getTouch())) {
        Serial.println("เริ่มต้น LVGL ไม่สำเร็จ");
        while (true) {
            delay(1000);
        }
    }

    /* ---- 3. สร้างหน้าจอ ---- */
    /* LVGL ไม่ thread-safe จึงต้องล็อกก่อนเรียก API จากนอก LVGL task */
    Serial.println("กำลังสร้างหน้าจอ...");
    lvgl_port_lock(-1);
    ui_payment_init(kTerminal, onPaymentExit);   /* สร้างไว้ก่อน ยังไม่แสดง */
    ui_menu_create(kMenuConfig, onCheckout);     /* หน้าเมนูแสดงเป็นหน้าแรก */
    lvgl_port_unlock();

    Serial.printf("พร้อมขาย มีสินค้า %d รายการ\n", kMenuCount);

    /* ---- 4. ต่อเครือข่าย (ไม่บล็อก - ทยอยต่อให้เองใน loop) ---- */
    payment_client::begin(onPaymentReceived, onLinkChanged);
}

void loop()
{
    /* ขับ MQTT และการต่อใหม่อัตโนมัติ ส่วน LVGL วิ่งอยู่ใน task ของตัวเองแล้ว */
    payment_client::loop();
    delay(10);
}
