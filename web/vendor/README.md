# Third-party code vendored as-is

## esptool-js

Espressif's own browser-side ESP flasher, used by `flash.html`.

| | |
|---|---|
| Project | https://github.com/espressif/esptool-js |
| Version | 0.7.1 |
| License | Apache-2.0 (Copyright 2023 Espressif Systems (Shanghai) Co. Ltd.) |
| Source | `https://cdn.jsdelivr.net/npm/esptool-js@0.7.1/bundle.js` |
| Size | 315,949 bytes |

No byte was modified. Verify with:

```bash
curl -sS https://cdn.jsdelivr.net/npm/esptool-js@0.7.1/bundle.js | cmp - web/vendor/esptool-js-0.7.1.bundle.js
```

It is the `bundle.js` build, which already contains pako and the per-chip stub
loaders, so a plain `import` works with no importmap and no network at runtime.

It is vendored rather than loaded from a CDN so that the installed PWA can
still flash a board with no internet, and so the page does not depend on a file
that might change or disappear from a CDN.

## Upgrading

```bash
curl -sS https://cdn.jsdelivr.net/npm/esptool-js@<new>/bundle.js -o web/vendor/esptool-js-<new>.bundle.js
```

Then update the `import` in `web/flash.html`, the file list in `web/sw.js`, and
the table above, and delete the old file. Check the API as you go: 0.7.1
requires `fileArray[].data` to be a `Uint8Array` and accepts
`flashMode/flashFreq/flashSize = "keep"`, where all three set to "keep" means no
byte of the firmware image is rewritten.
