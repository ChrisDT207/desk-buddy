# Desk Buddy

A little ESP32 robot face that lives on your desk. It blinks, looks around, falls asleep when you leave and smiles when you come back.

<!-- Add a photo here: ![Desk Buddy](photo.jpg) -->

## What it does

- Animated eyes that blink, look around and smile
- Falls asleep after 5 minutes without movement and wakes when it notices you
- Smiles, grins, frowns or snores to match its mood
- Sweats at 36°C or hotter and shivers at 17°C or colder
- Shows the time, temperature and humidity every 30 seconds
- Looks sleepy between 22:00 and 06:00
- Chirps, plays little tunes and grumbles (quiet at night, and you can mute it)
- Grins when you pat its head (the blue button)
- Runs a focus timer with breaks, and an alarm with snooze
- Has a web page for its mood, messages, sounds, timer and alarm

## Parts

- 38-pin ESP32 development board
- 0.96" 128x64 I2C OLED (SSD1306)
- HC-SR501 PIR motion sensor
- DHT11 temperature and humidity module (the 3-pin version)
- Passive buzzer and a 220 ohm resistor
- 2 push buttons, and 2 more 220 ohm resistors to link them to ground
- Breadboard and 15 jumper wires

## Wiring

Unplug the USB before changing any wires. Pin positions vary between boards, so follow the printed labels.

| Part | Pin | ESP32 |
|---|---|---|
| OLED | VCC | 3V3 |
| OLED | GND | GND |
| OLED | SCL | GPIO 22 |
| OLED | SDA | GPIO 21 |
| PIR | VCC | 5V |
| PIR | OUT | GPIO 19 |
| PIR | GND | GND |
| DHT11 | VCC | 3V3 |
| DHT11 | DATA | GPIO 18 |
| DHT11 | GND | GND |
| Buzzer | + | GPIO 25, through the 220 ohm resistor |
| Buzzer | - | GND |
| Blue button | one side | GPIO 26 |
| Blue button | other side | GND, through a 220 ohm resistor |
| Red button | one side | GPIO 27 |
| Red button | other side | GND, through a 220 ohm resistor |

## Upload the code

1. Install [Arduino IDE](https://www.arduino.cc/en/software) and add **esp32 by Espressif Systems** in the Boards Manager. This was built with version 3.3.12. No extra libraries are needed.
2. In the `desk_buddy` folder, copy `wifi_settings.example.h` to a new file called `wifi_settings.h`.
3. Type your 2.4GHz Wi-Fi name and password into `wifi_settings.h`. Git ignores this file, so your details stay on your computer. To run without Wi-Fi, leave the placeholders as they are.
4. Open `desk_buddy/desk_buddy.ino`, choose the **ESP32 Dev Module** board and your port, then upload.

Sleep times, temperature limits and the time zone are near the top of `desk_buddy.ino`. The time zone is set to South Africa (UTC+2).

## Buttons

| | Blue: head pat | Red: timer |
|---|---|---|
| Tap | Makes it happy | Starts, pauses or continues the focus timer |
| Hold for 1 second | Shows the time and temperature | Cancels the timer or a snooze |
| While the alarm rings | Snoozes | Stops the alarm |
| While it's asleep | Wakes it | Wakes it and starts or continues the timer |

The alarm needs Wi-Fi after each restart, because that's where the clock gets the time. It rings even when sounds are muted.

## Control it

Desk Buddy shows its address on the screen when it connects. Open that address, or `http://deskbuddy.local`, on a device on the same Wi-Fi.

The page has no password, so anyone on your network can use it. Don't make it reachable from the internet.

### Windows app (optional)

`app_source` contains a small app that finds Desk Buddy and opens its page in its own window. To build it, run this in PowerShell from the main folder:

```powershell
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /target:winexe /win32icon:app_source\DeskBuddy.ico /r:System.Windows.Forms.dll "/out:Desk Buddy.exe" app_source\DeskBuddy.cs
```

If the app can't find Desk Buddy, save its address in a file called `address.txt` next to the app.
