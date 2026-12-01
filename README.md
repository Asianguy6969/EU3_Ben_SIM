# EU3 BEN5 - pump control firmware

EU3 panel firmware for **HT66F2370**, panel label **bEn5**, Tuya version **5.0.0**.
This repository contains the latest verified non-OTA BEN5 project and its updated reference PDF.

## Start here

- [Reference PDF: panel menus, operating flow and detailed function list](docs/EU3_BEN5_Reference.pdf)
- [Function list (CSV)](docs/function_list.csv)
- [Editable menu diagram](docs/diagrams/menu_navigation.svg) and [operating-flow diagram](docs/diagrams/operating_flow.svg)
- [Firmware project](firmware/EU3_C.pjtx)
- [BEN5 programming image](firmware/prebuilt/EU3_C_BEN5_5.0.0.MTP)
- [Firmware build/programming instructions](firmware/README.md)
- [Validation scope and known issues](firmware/VALIDATION.md)
- [BEN5 board retest checklist](firmware/docs/BEN5_RETEST.md)

## Build

1. Download or clone the complete repository into a writable folder.
2. Open `firmware/EU3_C.pjtx` in Holtek HT-IDE3000 V8.x with HT66F2370 support.
3. Select **Build > Rebuild All**. The IDE supplies the Holtek compiler, device header and system libraries.
4. The generated image is `firmware/EU3_C.MTP`. The prebuilt image above is also included.

Python is not needed to compile or run the firmware. The C test sources are preserved as release evidence; their original host-test runners belong to the development workspace and are not part of the MCU project.

## Scope and provenance

The firmware includes local presets, Power/Speed modes, priming, schedules, digital and analogue inputs, motor-driver communication, Tuya reporting and persistent settings.
It contains **no OTA bootloader or OTA LED-test project**. Experimental code-size optimizations are not included.

The 16 current build inputs were checked byte-for-byte against the preserved BEN5 release ZIP. The source, programming image and existing native verification records match. The recorded native build has zero errors and warnings, with 19,560 ROM words and 1,134 RAM bytes. These are existing verified results; uploading does not constitute a new hardware test.

The PDF was reviewed on 1 December 2026 against this source. Use it for the current menu and reporting behavior; the preserved firmware documentation also includes historical reference notes. Paths in the PDF's evidence column are relative to `firmware/`.

The reported physical 4-20 mA input fault and several reference/hardware/cloud checks remain open. See the validation documents before board acceptance.

`firmware/SHA256SUMS.json` preserves the original release manifest. `UPLOAD_MANIFEST.json` records the uploaded files and their source provenance. The PDF's source hashes are in `docs/source_manifest.json`. I DIDNT PROOF READ, README WRITTEN BY AI
