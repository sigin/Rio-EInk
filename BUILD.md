# Rio E-Ink 1.4.0 4G (experimental)

GDEY075T7 / UC8179 800x480, XIAO ESP32-S3 Plus. Four-gray register waveform using GxEPD2_4G 1.0.9. Full refresh only. Previous 1.3.2 mono remains an alternative. No repartition and no Wi-Fi reset.

- Source: concatenate `source/1.4.0/part-*` to `source.zip`, verify `source140.sha256`, extract. Sources for monochrome 1.3.2 are still stored under `source/1.3.2/` and its original commit.
- All 108 scenes packed 2bpp (MSB first, black=0, white=3); losslessly zlib-compressed separately, checked on render. Arduino ESP32-S3 ROM tinfl inflater, heap/PSRAM decoder and buffer. Canvas allocated in PSRAM, host renderer zlib. Gray glyphs and icons generated offline at native size.
- To reproduce artwork use the original `Rio_EInk_TRMNL_7.5_v1.3.0_108_cenas.zip` artwork folder as input to `artwork/build_gray.py`. Source offers 81 original grayscale sheets/crops and 27 prior 1-bit assets. Font and icon generator scripts included. Four-shade preview is idealized; real panel response is not hardware tested.
- Build uses pinned Arduino SDK and libraries; verifies exact partition and image integrity, then packages Windows updater.
