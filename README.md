

https://github.com/user-attachments/assets/23773ec2-e215-4f1a-838e-ef776233e371







# stm32-smart-door-lock
# STM32 Smart Door Lock Security System

A keypad-controlled smart door lock built on the **STM32F103C8T6 (Blue Pill)** microcontroller featuring real-time LCD feedback, servo latch actuation, and wrong-attempt lockout alerts.

## Hardware Components
* **Microcontroller:** STM32F103C8T6 (Blue Pill) + ST-Link V2 Programmer
* **Input:** 4x4 Matrix Membrane Keypad
* **Display:** 16x2 Character LCD with PCF8574 I2C Backpack
* **Actuator:** SG90 Micro Servo Motor
* **Indicators:** 5V Active Buzzer, Red & Green Status LEDs (1kΩ current-limiting resistors)

## Pinout Mapping

| Peripheral | Pin / Signal | STM32 Blue Pill Pin | Interface |
| :--- | :--- | :--- | :--- |
| **16x2 I2C LCD** | SDA / SCL | PB7 / PB6 | Hardware I2C1 |
| **4x4 Keypad** | Rows 1–4 | PA0 – PA3 | GPIO Input (Pull-up) |
| **4x4 Keypad** | Cols 1–4 | PA4 – PA7 | GPIO Output |
| **SG90 Servo** | Signal (PWM) | PA8 | Timer PWM |
| **5V Buzzer** | Signal (+) | PB0 | GPIO Output |
| **Status LEDs** | Green / Red | PB1 / PB10 | GPIO Output |

## Features
* **Masked Passcode Entry:** Displays `*` characters on the 16x2 LCD during entry.
* **Auto-Relock:** Unlocks the servo latch for 4 seconds upon valid passcode entry (`#` to submit, `*` to clear/lock).
* **Intrusion Alert:** Triggers an audible buzzer alarm after 3 consecutive incorrect passcode attempts.

## Future Improvements
* Port firmware from Arduino framework to bare-metal **STM32CubeIDE (HAL/LL drivers)**.
* Replace polling delays with **Hardware Timers and EXTI interrupts**.
* Store custom passcodes in **non-volatile Flash/EEPROM** so passwords persist across power cycles.

