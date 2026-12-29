# PLC / robot interface

One telegram of 22 bytes in each direction. Both directions use the same layout for now.
Bytes are counted from 1. 2-byte values are big-endian (high byte first).

| Byte  | Content    | Format |
|-------|------------|--------|
| 1     | State bits | see below |
| 2     | unused     | 0 |
| 3-4   | Error state | unsigned, sent by the application, see below; 0 = no error |
| 5-6   | App ID     | unsigned, 1-65535 |
| 7-8   | Sensor ID  | unsigned, 1-65535 |
| 9-10  | unused     | 0 |
| 11-12 | Result X   | signed, 1 = 0.1 mm |
| 13-14 | Result Y   | signed, 1 = 0.1 mm |
| 15-16 | Result Z   | signed, 1 = 0.1 mm |
| 17-18 | Yaw        | signed, 1 = 0.01° |
| 19-20 | Pitch      | signed, 1 = 0.01° |
| 21-22 | Roll       | signed, 1 = 0.01° |

## Connection

TCP. The PLC is the server, the application connects to it (IP address and port are set per interface on the
Communication Interface page; default port 2000). No header: each telegram is exactly 22 bytes, one after the other.
Each side sends when its telegram changes and at least every 100 ms. No telegram for 3 s = connection lost.

`build/PlcSimulator.out` plays the PLC for tests without hardware.

## States (byte 1)

| Bit | PLC sends | Application answers | What the application does |
|-----|-----------|---------------------|---------------------------|
| 0   | Reset     | Reset               | Stops everything. No App is running. Always accepted. |
| 1   | Ready     | Ready               | Waits for Prepare. |
| 2   | Prepare + App ID + Sensor ID | Prepare ("Prepared") | Selects the App, checks sensor and ZeroMeasurement. |
| 3   | Scan      | Scan ("Scanned")    | Takes one scan. |
| 4   | Process   | Process, then Done + result | Compares the scan with the ZeroMeasurement. |
| 5   | Done      | Done + result       | Keeps the result until the next command. |
| 6-7 | unused    | 0                   | |

- Set exactly one bit per command, and set the IDs before or together with Prepare.
- A command is executed once, when its bit appears. To send the same command again, clear the bit first.
- Clearing all bits is not a command; the last answer stays.
- After Done, send Scan for the next wheel of the same App, or Ready / Prepare to change the App.
- **Refused or failed command:** the application sends no state bit (byte 1 = 0) and an error code in byte 3-4.
  The next accepted command clears the error. Reset is always accepted.

## Error states (byte 3-4)

| Code | Name | When | Sent after |
|------|------|------|-----------|
| 101 | SensorConnectionError | The sensor is not connected | Prepare, Scan |
| 102 | SensorGrabFailed | The scan returned no data | Scan |
| 103 | SensorIsNotCalibrated | Camera or hand-eye calibration is missing | Prepare, Scan |
| 201 | ZeroMeasurementNotPresent | The App has no captured ZeroMeasurement, or its file cannot be read | Prepare |
| 301 | AppIDNotFound | No App has this ID | Prepare |
| 302 | SensorIDNotFound | No sensor has this ID | Prepare |
| 303 | PrepareFailed | The App belongs to another sensor or interface, or no wheel can be measured in its ZeroMeasurement | Prepare |
| 304 | ConnectionLost | The connection to the PLC broke. Sent after reconnecting, until the first command | - |
| 305 | ProcessingFailed | The wheel was not found in the scan | Process |
| 306 | InvalidResult | The pose difference does not fit into the telegram | Process |
| 307 | InvalidCommand | Wrong order of commands, or more than one state bit | any |

## Result

The movement from the ZeroMeasurement wheel to the scanned wheel, in the axes of the **sensor** (Z = viewing direction):
X, Y, Z move the wheel centre, and the rotation R = Rz(Yaw) · Ry(Pitch) · Rx(Roll) turns the wheel about that centre.
Yaw is the turn on the axle. All bolt holes look alike, so Yaw is the smallest turn that fits (±36° for 5 holes).
