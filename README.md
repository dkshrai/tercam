# TerCam

An ESP32-S3 camera prototype using an OV7670 sensor. The sketch in [cam.ino](cam.ino) serves a small web page that loads raw camera frames over local Wi-Fi.

## What the sketch does

- Configures the OV7670 for 320 × 240 RGB565 frames and a single frame buffer.
- Serves the browser interface at `/` and binary camera frames at `/raw`.
- Converts RGB565 frames to RGBA in a browser canvas; the interface can pause the feed and save a PNG snapshot.
- The hardware shutter button is debounced and prints a serial message; it does not yet save an image.

## Setup notes

The sketch uses the ESP32 Arduino camera, Wi-Fi and WebServer libraries. The GPIO mapping in `cam.ino` is specific to the prototype board and needs to agree with the actual wiring. Supply Wi-Fi credentials locally; do not commit them. The serial monitor prints the camera's local address after connecting.

The server is intended for a trusted local network. It has no authentication or encrypted transport, so it should not be exposed to the internet or used to record people without their consent. The repository does not include hardware validation results or performance benchmarks.

Next steps: verify the wiring and color conversion on the board, handle network disconnects, and connect the physical shutter to a capture action.

Author: Daksh Rai
