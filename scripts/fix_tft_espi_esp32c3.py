from pathlib import Path

Import("env")

driver = (
    Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV")
    / "TFT_eSPI" / "Processors" / "TFT_eSPI_ESP32_C3.h"
)
# Arduino-ESP32 2.0.17's REG_SPI_BASE expects hardware register index 2.
# SPI2_HOST is the separate driver ID (1) and maps to address zero here.
original = "#define SPI_PORT SPI2_HOST"
corrected = "#define SPI_PORT 2"
source = driver.read_text()
if source.count(original) == 1 and corrected not in source:
    driver.write_text(source.replace(original, corrected))
elif original in source or corrected not in source:
    raise RuntimeError("Unexpected TFT_eSPI ESP32-C3 SPI_PORT definition")
