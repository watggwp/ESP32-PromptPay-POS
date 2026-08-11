/**
 * @file ui_theme.h
 * @brief โทนสีและระยะมาตรฐานของหน้าจอ - แก้ที่นี่ที่เดียวแล้วเปลี่ยนทั้งแอป
 */
#pragma once

#include <lvgl.h>

/* --- พื้นหลัง / พื้นผิว --------------------------------------------------- */
#define COL_BG          lv_color_hex(0x060A13)  /**< พื้นหลังหลัก (น้ำเงินเข้มเกือบดำ) */
#define COL_BG_GRAD     lv_color_hex(0x0E1729)  /**< ปลายไล่เฉดของพื้นหลัง */
#define COL_TOPBAR      lv_color_hex(0x0B1220)
#define COL_SURFACE     lv_color_hex(0x141E33)  /**< การ์ดบนพื้นหลัง */
#define COL_SURFACE_2   lv_color_hex(0x1B2740)  /**< ปุ่มรอง / ชิป */
#define COL_STROKE      lv_color_hex(0x243352)  /**< เส้นขอบ / เส้นคั่น */

/* --- ตัวอักษร ------------------------------------------------------------- */
#define COL_TXT_HI      lv_color_hex(0xF2F6FF)  /**< ข้อความหลัก */
#define COL_TXT_MID     lv_color_hex(0x93A3C4)  /**< ข้อความรอง */
#define COL_TXT_LO      lv_color_hex(0x5E6D8E)  /**< ข้อความจาง / หมายเหตุ */
#define COL_ON_CARD     lv_color_hex(0x0B1220)  /**< ข้อความบนการ์ดสีขาว */
#define COL_ON_CARD_MID lv_color_hex(0x5A6782)

/* --- สีหลัก / สถานะ ------------------------------------------------------- */
#define COL_ACCENT      lv_color_hex(0x1668E3)  /**< น้ำเงินพร้อมเพย์ */
#define COL_ACCENT_2    lv_color_hex(0x22B6F0)  /**< ปลายไล่เฉดฟ้า */
#define COL_SUCCESS     lv_color_hex(0x16C784)
#define COL_WARN        lv_color_hex(0xFFB020)
#define COL_DANGER      lv_color_hex(0xFF5C5C)
#define COL_WHITE       lv_color_hex(0xFFFFFF)

/* --- ผังหน้าจอ (จอจริง 800x480) ------------------------------------------- */
#define SCR_W           800
#define SCR_H           480
#define TOPBAR_H        58
#define PAD_EDGE        20   /**< ระยะขอบจอ */
#define GAP             20   /**< ช่องไฟระหว่างคอลัมน์ */

#define QRCARD_X        PAD_EDGE
#define QRCARD_Y        74
#define QRCARD_W        352
#define QRCARD_H        386

#define RIGHT_X         392
#define RIGHT_W         388

/* --- รัศมีมุม ------------------------------------------------------------- */
#define R_CARD          24
#define R_PANEL         18
#define R_BTN           14
#define R_PILL          999
