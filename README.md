# fakeG5EspNow

Bench-only ESP32 source for the climb-data pipeline:

`fakeG5EspNow -> ESP-NOW -> espNowBleBridge -> BLE -> climbDataAndroid`

Every logical report contains the exact `TEST=1` token. Winglevlr rejects
such reports before parsing flight data. The source uses the production `G5`
route, ReliableStream framing, channel 1, and the 181-byte one-packet guard.

The default scenario sends a smooth repeating climb/descent profile at 5 Hz.
Serial output at 115200 shows sequence, producer time, and report length.

## PALT units

Production G5 `PALT` is meters on the wire. The synthetic source retains its
intended 1000--3500-foot physical profile but converts it to meters for the
wire. `TEST=1` still
ensures winglevlr rejects these packets, but phone/capture consumers use them to
exercise altitude and VSI calculations.

Build with `make -j2`; flash with
`make upload UPLOAD_PORT=/dev/ttyUSB0`.
