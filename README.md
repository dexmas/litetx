# LiteTX — *Keep it simple!*

Open-source firmware and browser configurator for the RadioMaster T8L.

An experimental target also supports the STM32F205 LiteRadio 2 with the Crossfire and Bluetooth modifications in [dexmas/opentx](https://github.com/dexmas/opentx/tree/literadio2-crsf-bt). Startup, USB configuration, Crossfire parameters and ROM DFU have passed initial bench checks; flight validation is pending. This is a specific modified board, not general LiteRadio 2 SE support. See the [target notes](src/targets/literadio2_stm32f205/README.md) and [pilot guide](docs/guide/literadio2.md).

- [Read the Documentation](https://litetx.jrsn.one)
- [Open Web Configurator & Flasher](https://litetx.jrsn.one/configurator/)

## Build Manually

Requires `arm-none-eabi-gcc` (ARM GCC toolchain), `make` (`mingw32-make` on Windows), and Node.js (for WebUI / Docs).

### Firmware
```sh
make -j8            # builds build/t8l/litetx_t8l.bin (.hex, .elf)
make -j8 literadio2 # builds build/literadio2/litetx_literadio2.bin (.hex, .elf)
make clean          # remove build output
```
*(On Windows, use `mingw32-make` instead of `make`.)*

### Web Configurator
```sh
cd webui
npm install
npm run dev         # local dev server
npm run build       # production build -> webui/dist/
```

### Documentation
```sh
cd docs
npm install
npm run dev         # local preview
npm run build       # production build -> docs/.vitepress/dist/
```

### Tests
```sh
make test           # runs tests/run.sh (Linux / WSL)
```

## License

Released under the [GNU General Public License v2.0 (GPL-2.0)](LICENSE).

## Author

**Jerson Carin**

*LiteTX is an independent open-source project and is not affiliated with or endorsed by RadioMaster.*
