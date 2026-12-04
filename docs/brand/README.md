# Brand

| File | Use |
|---|---|
| `kofi-cover.png` | Ko-fi page cover, 1920 × 640 |
| `kofi-cover.html` | its source, in the website's fonts and palette |

Re-render the cover after editing its source:

```sh
google-chrome --headless=new --hide-scrollbars --allow-file-access-from-files \
  --window-size=1920,640 --virtual-time-budget=3000 \
  --screenshot="$PWD/docs/brand/kofi-cover.png" "file://$PWD/docs/brand/kofi-cover.html"
```

The favicon is `site/favicon.svg`: the M of the wordmark, from Archivo at weight 900, width 125.
