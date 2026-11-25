# Phase 0 baseline checklist

Run these on each unit before and after flashing Phase 0 firmware. Record results in the table at the end.

## Pins and calibration
- [ ] do_it_lady flow pin is 33 and calibration is 29.5 (`/data` pulses rise during a fill)
- [ ] two_it_lady flow pin is 13 and calibration is 27.5
- [ ] RO TDS on GPIO 34, city TDS on GPIO 35

## Relay safety
- [ ] Relay reads OFF immediately after power-on, before Wi-Fi connects (watch the relay LED or meter)
- [ ] A fill stops at the target volume
- [ ] With the supply disconnected, the fill stops after the stall timeout and shows "no flow (stalled)"
- [ ] A fill stops at the max fill time even with flow present
- [ ] Reboot during a fill leaves the relay OFF
- [ ] Reloading the page or re-sending a request does not start a fill

## Flow measurement
- [ ] Pulses per second match a manual timed measurement (e.g., 1 L in a bucket)
- [ ] Total liters on `/data` match the bucket volume within 2%
- [ ] No pulses are dropped during a fill (pulse count on the scanner matches `/data`)

## TDS (after the 3.3 V reference change)
- [ ] Readings are recalibrated against a known solution, since `tds_factor` was tuned for 5.0 V
- [ ] Record the new reading for a 0 ppm reference (distilled water) and a known standard

## MQTT
- [ ] Messages still publish to `brewcast/history/<unit>` every 5 s
- [ ] Payload format is unchanged for spark-two

## Results
| Date | Unit | Check | Result | Notes |
|------|------|-------|--------|-------|
|      |      |       |        |       |
