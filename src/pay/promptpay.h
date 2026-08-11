/**
 * @file promptpay.h
 * @brief สร้าง payload สำหรับ QR พร้อมเพย์ตามมาตรฐาน EMVCo QR Code (Thai QR Payment)
 *
 * payload ที่ได้เป็นสตริง ASCII ล้วน เอาไปใส่ lv_qrcode_update() ได้ตรง ๆ
 * และสแกนด้วยแอปธนาคารไทยได้จริงถ้าใส่เลขพร้อมเพย์ที่ถูกต้อง
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>

namespace promptpay {

/** ประเภทบัญชีปลายทางของพร้อมเพย์ */
enum class Target {
    Mobile,      /**< เบอร์มือถือ 10 หลัก เช่น "0812345678" */
    NationalID,  /**< เลขประจำตัวประชาชน / เลขนิติบุคคล 13 หลัก */
    EWallet,     /**< รหัส e-Wallet 15 หลัก */
};

/**
 * @brief สร้าง payload EMVCo สำหรับ QR พร้อมเพย์
 *
 * @param target  เลขบัญชีปลายทาง (มีขีด เว้นวรรค หรือวงเล็บปนได้ ฟังก์ชันตัดทิ้งให้)
 * @param type    ประเภทของ @p target
 * @param satang  ยอดเงินหน่วยสตางค์ ใส่ <= 0 เพื่อสร้าง QR แบบไม่ระบุยอด
 *
 * @return payload พร้อมใช้ หรือสตริงว่างถ้า @p target ผิดรูปแบบ
 *
 * @note ใช้หน่วยสตางค์เป็นจำนวนเต็มตลอดทาง เพราะยอดเงินคือตัวระบุออเดอร์
 *       การเทียบ double อาจพลาดได้ (25.37 != 25.37 ในเลขทศนิยมฐานสอง)
 */
std::string build(const char *target, Target type, int32_t satang);

/** รุ่นรับหน่วยบาท - แปลงเป็นสตางค์แล้วเรียกตัวข้างบน */
std::string build(const char *target, Target type, double amountBaht);

/**
 * @brief CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, ไม่กลับบิต, ไม่ XOR ท้าย)
 *
 * เปิดเป็น public ไว้เพื่อเขียนเทสต์ตรวจสอบกับค่าอ้างอิงได้
 */
uint16_t crc16(const char *data, size_t len);

/**
 * @brief จัดรูปแบบยอดเงินสำหรับแสดงผล เช่น 123050 สตางค์ -> "1,230.50"
 *
 * แยกออกมาจาก build() เพราะ payload ต้องใช้รูปแบบดิบ (ไม่มีตัวคั่นหลักพัน) ตามสเปก
 */
std::string formatSatang(int32_t satang);

/** รุ่นรับหน่วยบาท เช่น 1230.5 -> "1,230.50" */
std::string formatAmount(double amountBaht);

/** ปัดยอดบาทเป็นสตางค์แบบจำนวนเต็ม (ปัดครึ่งขึ้น) */
int32_t toSatang(double amountBaht);

}  // namespace promptpay
