# IoT Smart Parking System

This repository contains the firmware and hardware architecture for our IoT Smart Parking System. The project uses an ESP32 microcontroller to monitor parking space availability in real-time and syncs that data directly to a cloud database so it can be accessed by our soon to come frontend app.

## Team Members
* Anelisiwe Matsotsi - ST10328767
* Anique Campher - ST10438712
* Coddell Chikomo - ST10450661
* Natasha Afonso - ST10266906
* Kyle Daniels - ST10433896
* Natheer Jardien - ST10435542

---

## Hardware Components
Here is a list of the physical parts we used to bring this project to life:
* **ESP32 Microcontroller (DOIT DevKit V1):** The brain of our operation. We chose this because it has built-in wifi and Bluetooth capabilities.
* **AJ-SR04M Ultrasonic Sensor:** A waterproof distance sensor. We use this to physically detect if a car is parked in the bay.
* **LEDs:** Used for quick visual feedback so we can see if a parking spot is taken just by looking at the physical setup (Blue to OCCUPIED and Yellow to VACANT).
* **Female-to-Female Wires:** To connect everything together without needing to solder.

---

## Wiring and Connections
We kept the physical wiring as clean and simple as possible. Here is how everything connects to the ESP32:

* **Power:** The sensor is powered using the VIN (5V) pin on the ESP32, and the ground goes to a standard GND pin.
* **Sensor Trigger & Echo:** We wired the Trigger and Echo pins from the sensor to specific digital GPIO pins on the ESP32 so the board can send and receive signals.
* **Software Grounding:** To make wiring easier on the breadboard, we set one of our GPIO pins (GPIO 19) permanently to `LOW` in the code, which acts as a handy "software ground" for our LEDs. 
* **LEDs:** Connected to standard GPIO pins to turn on/off depending on the parking state.

---

## Code Configuration
Before running the project, a few things need to be set up in the `main.cpp` file:
1. **Wi-Fi Credentials:** We input our local network SSID and password so the ESP32 can connect to the internet. 
2. **Firebase Setup:** We include our Firebase Realtime Database URL and Web API Key. The code uses these to securely authenticate the board with Google's cloud servers.
3. **Libraries:** We use the `Firebase-ESP-Client` by Mobizt to handle all the heavy lifting for the cloud connection.

---

## How It All Works (The Workflow)

Here is a quick run through of how our system operates from start to finish:

### 1. Flashing the Board
We use **PlatformIO** (inside VS Code) to manage our project instead of the standard Arduino IDE. When we hit "upload", PlatformIO compiles all our C++ code, bundles it with the necessary wifi and Firebase libraries, and flashes it directly onto the ESP32 via a USB cable. 

### 2. Reading the Sensor
Once the ESP32 is powered on and connected to wifi, it starts checking the parking bay. We programmed a non-blocking timer (using `millis()`) so the board checks the distance every 1.5 seconds without freezing up the rest of the system. 
The ESP32 sends a tiny electrical pulse to the sensor's Trigger pin. The sensor fires out a soundwave, and when the sound bounces off a car and comes back, the Echo pin catches it.

### 3. Converting the Data
Our code takes the time it took for that soundwave to travel back and forth and runs it through a simple math formula (using the speed of sound) to convert that time into a distance in centimeters. If the distance is short (e.g. under 100cm), we know a car is in the spot. If its long, the spot is empty. We also added a debouncing feature in the code so a person just walking past the sensor doesn't accidentally trigger a false reading.

### 4. Storing on Firebase
When the ESP32 registers a solid change (a car has officially parked or officially left), it jumps into action. It takes that new true/false state and securely sends it over wifi directly to our Firebase Realtime Database. Because the database is "real-time", the moment the ESP32 pushes the update, the cloud data changes instantly, making it ready for our React frontend to pull down and display to a user.

---

## References

References:

Mobizt, 2026. Firebase-ESP-Client. [online] Available at: <https://github.com/mobizt/Firebase-ESP-Client> [Accessed 21 July 2026].
- what was used: the #include <Firebase_ESP_Client.h> library, local token generation, and the Firebase.RTDB logic
- how it was useful: this allowed the board to bypass googles cloud security rules and push live parking state data directly to the 
  realtime database without us needing to build or host a custom api

Espressif Systems, 2026. arduino-esp32. [online] Available at: <https://github.com/espressif/arduino-esp32> [Accessed 16 July 2026].
- what was used: the #include <WiFi.h> and #include <Arduino.h> frameworks, plus core hardware functions like pinMode() and digitalWrite()
- how it was useful: this is the official manufacturer framework that actually gave the esp32 the ability to connect to the local network 
  and tweak the physical gpio pins to switch the leds and create the software ground

Arduino, 2026. ArduinoCore-API. [online] Available at: <https://github.com/arduino/ArduinoCore-API> [Accessed 16 July 2026].
- what was used: the pulseIn(), delayMicroseconds() and millis() functions
- how it was useful: instead of relying on a pre built sensor library, this core api gave us the microsecond timing needed to 
  calculate the aj-sr04m soundwave flight time and the non-blocking timer logic to prevent the main loop from freezing

PlatformIO, 2026. platformio-core. [online] Available at: <https://github.com/platformio/platformio-core> [Accessed 17 July 2026].
- what was used: the build environment and platformio.ini configuration architecture (similar to Arduino allowing us to flash the esp32)
- how it was useful: standard arduino ide struggles with massive libraries, so this core system was used to successfully compile the heavy 
  firebase and wifi c++ libraries and flash them to the limited memory of the esp32
