# Smart IoT-Based Medical Box for Automated Medicine Reminder and Health Monitoring

## Overview

The Smart IoT-Based Medical Box is an intelligent healthcare solution designed to improve medication adherence and monitor patient health in real-time. The system automatically reminds patients to take medicines, verifies medicine intake through compartment detection, monitors vital signs, and sends alerts to caregivers using IoT technologies.

The project aims to assist elderly people, chronic patients, and individuals who often miss their medication schedules by providing a reliable and automated healthcare monitoring system.

---

## Problem Statement

Medication non-adherence is one of the major challenges in healthcare. Patients often forget to take medicines on time, take incorrect dosages, or miss doses entirely, leading to serious health complications.

Traditional pill organizers and reminder applications do not provide medication verification, health monitoring, or real-time caregiver communication.

This project addresses these limitations by integrating medicine scheduling, health monitoring, and IoT-based alert systems into a single smart device.

---

## Objectives

* Automate medicine reminders.
* Verify medicine intake using compartment detection.
* Monitor Heart Rate and Blood Oxygen (SpO₂).
* Notify caregivers about missed doses.
* Generate alerts for abnormal health conditions.
* Provide real-time health monitoring through IoT platforms.
* Improve patient safety and medication adherence.

---

## Key Features

### Medication Management

* Automated medicine reminders.
* Compartment-based medicine verification.
* Missed dose detection.
* Audible buzzer alerts.
* OLED display notifications.

### Health Monitoring

* Heart Rate Monitoring.
* Blood Oxygen Saturation (SpO₂) Monitoring.
* Real-time health status display.
* Abnormal vital sign detection.

### IoT Connectivity

* Wi-Fi connectivity using ESP32.
* Real-time notifications through Telegram.
* Remote monitoring through Blynk.
* Cloud-based data access.

### Power Management

* Rechargeable Li-Ion Battery System.
* Battery Level Monitoring.
* Safe Charging using Battery Management System (BMS).

---

## System Architecture

The project follows a layered architecture:

### Physical Layer

Responsible for sensing and user interaction.

Components:

* Medicine Compartments
* Micro Switches
* MAX30100 Sensor
* OLED Display
* Buzzer

### Local Computing Layer

Responsible for processing and decision making.

Components:

* ESP32 Microcontroller
* Arduino Nano

### Cloud Computing Layer

Responsible for remote monitoring and notifications.

Platforms:

* Blynk IoT Platform
* Telegram Bot

### User Interaction Layer

Provides access to patients and caregivers through displays and mobile applications.

---

## Hardware Components

| Component                 | Purpose                                |
| ------------------------- | -------------------------------------- |
| ESP32                     | Main Controller and Wi-Fi Connectivity |
| Arduino Nano              | Compartment Detection                  |
| MAX30100                  | Heart Rate and SpO₂ Monitoring         |
| OLED Display              | Display Information                    |
| Micro Switches            | Detect Medicine Compartment Access     |
| Buzzer                    | Reminder Alerts                        |
| Logic Level Converter     | ESP32-Nano Communication               |
| Li-Ion Batteries          | Portable Power Supply                  |
| Battery Management System | Battery Protection                     |
| DC-DC Buck Converter      | Voltage Regulation                     |

---

## Software Requirements

* Arduino IDE
* Embedded C
* ESP32 Libraries
* MAX30100 Library
* Blynk IoT Platform
* Telegram Bot API

---

## Working Principle

1. The user configures medicine schedules.
2. The system continuously tracks real-time clock information.
3. At the scheduled time:

   * Buzzer generates an alert.
   * OLED displays reminder information.
4. User opens the medicine compartment.
5. Arduino Nano verifies the opened compartment.
6. ESP32 confirms whether the correct medicine was taken.
7. MAX30100 sensor measures Heart Rate and SpO₂.
8. Health information is displayed on OLED.
9. Data is transmitted to Blynk.
10. Missed doses generate caregiver alerts through Telegram.
11. Abnormal vital signs trigger emergency notifications.

---

## Technology Stack

### Hardware

* ESP32
* Arduino Nano
* MAX30100 Sensor
* OLED Display
* Li-Ion Battery System

### Programming

* Embedded C
* Arduino Framework

### IoT Platforms

* Blynk
* Telegram Bot

### Communication

* Wi-Fi
* Serial Communication

---

## Challenges Faced

* Reliable compartment detection using resistor ladder networks.
* Synchronization between ESP32 and Arduino Nano.
* Stable Wi-Fi communication.
* Accurate vital sign monitoring.
* Battery optimization for portable operation.

---

## Results

The developed prototype successfully:

* Provides medicine reminders at scheduled times.
* Detects medicine compartment usage.
* Monitors Heart Rate and SpO₂.
* Sends caregiver alerts for missed doses.
* Generates notifications for abnormal vital readings.
* Supports remote health monitoring through IoT platforms.

---

## Applications

* Elderly Care
* Home Healthcare
* Chronic Disease Management
* Assisted Living Systems
* Remote Patient Monitoring

---

## Future Enhancements

* Mobile Application Development
* Voice Assistant Integration
* AI-Based Health Prediction
* Cloud Analytics Dashboard
* Doctor Monitoring Portal
* Smart Prescription Management
* GPS-Based Emergency Assistance

---

## Skills Demonstrated

* Internet of Things (IoT)
* Embedded Systems
* ESP32 Programming
* Arduino Development
* Sensor Integration
* Healthcare Monitoring Systems
* Serial Communication
* Cloud Connectivity
* Telegram Bot Integration
* Blynk IoT Platform
* Real-Time Monitoring
* Embedded C Programming

---


