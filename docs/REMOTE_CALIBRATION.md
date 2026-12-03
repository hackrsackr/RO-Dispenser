# Provisioning and remote calibration

## 1. Provision once over USB
Open the serial monitor at 115200 baud and send:

    show
    wifi <ssid> <password>      (saves and reboots; ssid cannot contain spaces)
    mqtt 10.0.0.115 1883        (saves and reboots)
    token <8+ characters>       (admin token for /cal/ endpoints)

Credentials are stored in ESP32 flash (Preferences namespace "dispenser"). They are not in the repo.

## 2. Calibrate remotely
Replace `UNIT` with the unit's IP and `TOKEN` with the admin token.

    # check TDS pin voltages (compare pin1_mv/pin2_mv to a multimeter at each pin, to GND)
    curl "http://UNIT/cal/voltage?token=TOKEN"

    # flow run: start, fill with the normal DO IT LADY button, stop with STOP
    curl -X POST "http://UNIT/cal/start?token=TOKEN"
    # ...press DO IT LADY, let it run, press STOP...
    curl -X POST "http://UNIT/cal/stop?token=TOKEN"

    # enter the volume you measured (bucket or scale)
    curl -X POST "http://UNIT/cal/liters?token=TOKEN&value=1.25"

    # apply the suggested factor (takes effect immediately and survives reboot)
    curl -X POST "http://UNIT/cal/apply?token=TOKEN&value=29.5"

Repeat at least three runs of 1 L or more and average the suggested factors.

## Notes
- Calibration endpoints never touch the relay. The fill still runs through the normal button.
- If a fill reaches its target during a calibration run, the pulse counter resets and `/cal/stop` refuses the run. Raise the target on `/config` first, or stop with STOP.
- The DO IT LADY and STOP buttons are not yet protected by the token. Anyone on the LAN can start a fill.
