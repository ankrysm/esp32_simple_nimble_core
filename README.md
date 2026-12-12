
# ESP32 Simple NimBLE Core

ESP32 Simple NimBLE Core is an ESP-IDF example that turns an ESP32 into a
Bluetooth Low Energy (BLE) peripheral. A connected BLE application can send
text to the device and read the latest text response.
The project uses the NimBLE host and includes the ESP32 application setup,
GAP advertisement, GATT service, receive callback, and send helper.

## Requirements
- An ESP32 board supported by Espressif ESP-IDF
- ESP-IDF 5.x or newer
- A BLE-capable phone or PC
- nRF Connect for Mobile (Android or iOS) or a Chrome Browser (call `chrome://bluetooth-internals/#devices`) , for the example workflow
- A USB cable and serial/USB driver for the ESP32 board

The nRF Connect app is optional. Any BLE GATT client that supports reading,
writing, and custom 128-bit characteristics can use the service.

## Quick start
1. Install ESP-IDF and open an ESP-IDF terminal.
2. Connect the ESP32 by USB.
3. Set the target for the board:
   ```sh
   idf.py set-target esp32
   ```
   Replace `esp32` with a supported target if the board uses a different
   ESP32 family, such as `esp32c3`.
4. Build and flash:
   ```sh
   idf.py build
   idf.py -p PORT flash monitor
   ```
   Replace `PORT` with the serial port, for example `COM5` on Windows or
   `/dev/ttyUSB0` on Linux. Exit the serial monitor with `Ctrl+]`.
5. Open nRF Connect and scan for BLE devices.
6. Connect to a device named `BLE_monkey`.
7. Open the GATT service and find the `User Data` service.

## Using nRF Connect
The project exposes two characteristics in the primary `User Data` service:
| Item | UUID | Operation |
| --- | --- | --- |
| Service | `181C` | 16-bit primary GATT service |
| Write characteristic | `21CE62D2-58E5-48BB-BC4D-B18A40BC29AA` | Write text |
| Read characteristic | `21CE62D2-58E5-48BB-BC4D-B18A40BC29AB` | Read text |
UUIDs are formatted with the following byte order:
`21CE62D2-58E5-48BB-BC4D-B18A40BC29AA`.

### Send text to the ESP32
1. Expand the `User Data` service.
2. Select the write characteristic.
3. Choose **Write value**.
4. Enter a short text string.
5. Use the UTF-8 or ASCII text value option supported by the app.
The ESP32 invokes `data_proc_cb()` for each write. The example callback:
1. Logs the received text.
2. Adds a sequence number in the form `1:text`.
3. Stores the resulting text for the read characteristic.
For example, writing `hello` produces `1:hello`. Writing `world` next produces
`2:world`.

### Read text from the ESP32
1. Select the read characteristic in nRF Connect.
2. Choose **Read**.
The read value initially is `welcome`. It changes after a write because the
example callback replaces the read buffer with the numbered response.

## Data limits
- Text is limited to 20 bytes of storage in the GATT buffers.
- The maximum copied payload is 19 bytes because the final byte is reserved
  for the null terminator.
- The receive callback receives no embedded-null text, and binary payloads
  should not be used by the example as text.
- Sending a longer value safely truncates it to the available buffer.
For applications that need binary data or payloads larger than 19 bytes,
change `BLE_MESSAGE_LEN` and update the GATT and application buffer handling.

## Connection behavior
The service has a one-minute inactivity timeout. Read and write operations reset
the timeout. When the timeout expires, the ESP32 terminates the BLE connection
and the client must reconnect.
The application also restarts the NimBLE stack on a longer 20-minute cycle:
- BLE runs for 20 minutes.
- The stack is stopped for 10 seconds.
- The stack starts again and advertising resumes.
These intervals are set in `main/snc_main.c` and can be changed or removed for
a product application.

## Serial monitoring
Start the serial monitor with:
```sh
idf.py -p PORT monitor
```
Useful log tags include:
- `MAIN` for application lifecycle, callback, and heap messages
- `BLE_SRVC` for NimBLE, GAP, GATT, connection, and timer events
The log shows the BLE device name, connection status, characteristic writes,
read operations, and timeout actions.

## Application API
The reusable BLE implementation is in
`components/simple_nimble_core/snc_service.h`.

### Start the BLE service
```c
esp_err_t snc_init(data_processing cb, int timeout_millies);
```
- `cb` is called whenever a connected client writes the write characteristic.
- `timeout_millies` sets the inactivity timeout.
- The function returns `ESP_OK` when initialization succeeds.

Example:
```c
static int on_ble_data(const char *data)
{
    printf("Received: %s\n", data);
    snc_send_string_to_client("received");
    return 0;
}
esp_err_t result = snc_init(on_ble_data, 60000);
```

### Set the value returned by read
```c
void snc_send_string_to_client(const char *str);
```
This copies text into the read characteristic buffer. Passing `NULL` stores an
empty string.

### Stop the BLE service
```c
void snc_cleanup(void);
```
Call this before restarting or changing the NimBLE stack lifecycle.
The callback is optional at the API level. If `NULL` is passed, writes are
logged but no application callback runs.

## Customizing the example

### Change the received/write behavior
Edit `data_proc_cb()` in `main/snc_main.c`. It receives a null-terminated string
and can call `snc_send_string_to_client()` to set the next read value.

### Change the advertised device name
Change `DEVICE_NAME` in
`components/simple_nimble_core/snc_service.c`.

### Change the GATT IDs
Edit `data_svc_uuid`, `data_w_chr_uuid`, and `data_r_chr_uuid` in
`components/simple_nimble_core/snc_service.c`.
Keep the write and read UUIDs unique within the service. Update the UUID values
in this README and in any client application after changing them.

### Change the BLE and stack intervals
Edit these values in `main/snc_main.c`:
- `snc_timeout=60000`: inactivity timeout passed to NimBLE
- `cntdown=120` and `delay=10000`: 20-minute BLE run cycle
- `cntdown=1`: 10-second BLE-off cycle

## Troubleshooting

### The device does not appear in BLE scanning
- Confirm that the application was flashed and running.
- Verify that the ESP32 is not in the 10-second stack-stop part of the example
  cycle.
- Restart the ESP32 and start a new BLE scan.
- Check the serial log for NimBLE initialization or advertising errors.
- Confirm that the phone has Bluetooth enabled and location permissions enabled
  for the BLE scanning app.

### The device is visible but cannot connect
- Disconnect and remove the old pairing entry, then scan again.
- Restart nRF Connect.
- Check the `BLE_SRVC` and `MAIN` serial logs for connection or timeout messages.
- Rebuild and flash after changing target configuration.

### The write appears but the read value does not change
- Confirm that the write is successful in nRF Connect.
- Check the `MAIN` log for `received data`.
- Confirm that `data_proc_cb()` is calling
  `snc_send_string_to_client()`.
- Keep the response value to 19 or fewer bytes.

### The connection closes unexpectedly
The default inactivity timer closes a connection after 60 seconds without a
read or write. Increase `snc_timeout` or pass a larger timeout to `snc_init()`
when starting the service.

## Project structure
```text
.
|-- CMakeLists.txt
|-- main/
|   |-- CMakeLists.txt
|   `-- snc_main.c
|-- components/
|   `-- simple_nimble_core/
|       |-- CMakeLists.txt
|       |-- snc_service.c
|       `-- snc_service.h
|-- sdkconfig.defaults
`-- README.md
```