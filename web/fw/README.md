# web/fw — firmware images the `/flash` page can offer

This folder is empty in git: `.bin` files are build output, not source.

`web/flash.html` tries `fetch('fw/manifest.json')` when it loads.

- **No manifest:** the page still works, but the user has to pick a `.bin` from
  their own machine.
- **Manifest present:** an extra option appears, "use the firmware hosted here",
  and the page downloads the image itself.

Fill the folder with one command after a build:

```bash
cd firmware && pio run
python tools/dev/pack_fw.py
```

That copies `firmware.bin` and `firmware.factory.bin` here and writes the
`manifest.json` the page reads.

> Deploying the `web/` folder to a public host serves these files too. That is
> the point: anyone can then flash their own board without building first.
