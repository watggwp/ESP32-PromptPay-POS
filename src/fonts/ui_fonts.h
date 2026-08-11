/**
 * @file ui_fonts.h
 * @brief ฟอนต์ไทย (Sarabun) ที่แปลงเป็นบิตแมปสำหรับ LVGL
 *
 * ไฟล์ .c ในโฟลเดอร์นี้ถูกสร้างด้วย tools/gen_fonts.ps1 อย่าแก้ด้วยมือ
 * ทุกฟอนต์ครอบคลุม ASCII + ไทยเต็มช่วง (U+0E00-U+0E7F รวม ฿) + สัญลักษณ์
 * FontAwesome ของ LVGL จึงเขียน LV_SYMBOL_OK ปนกับข้อความไทยใน label
 * เดียวกันได้เลย ยกเว้น font_num_64 ที่ย่อเหลือแค่ตัวเลขกับ ฿ เพื่อประหยัดแฟลช
 */
#pragma once

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

LV_FONT_DECLARE(font_th_16);   /**< Regular 16px  - ข้อความกำกับ/หมายเหตุ */
LV_FONT_DECLARE(font_th_20);   /**< Regular 20px  - เนื้อความทั่วไป */
LV_FONT_DECLARE(font_th_26);   /**< SemiBold 26px - หัวข้อ/ปุ่ม */
LV_FONT_DECLARE(font_th_34);   /**< Bold 34px     - หัวเรื่องใหญ่ */
LV_FONT_DECLARE(font_num_64);  /**< Bold 64px     - ยอดเงิน (ตัวเลข + ฿ เท่านั้น) */

#ifdef __cplusplus
}
#endif
