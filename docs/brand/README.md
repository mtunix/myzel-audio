# Brand

| File | Use |
|---|---|
| `social-preview.png` | top of the root `README.md`, and GitHub's social preview (Settings → General → Social preview), the link card on Reddit, Discord, Mastodon and blogs, 1280 × 640 |
| `kofi-cover.png` | Ko-fi page cover, 1920 × 640 |

Each PNG has an HTML source next to it, in the website's fonts and palette. The social preview
takes the plugins' committed screenshots, so re-render it after those change, or
when a plugin is released. The social preview is uploaded by hand: GitHub has no API for it.

```sh
tools/brand.sh                  # all of them, with google-chrome or chromium
tools/brand.sh social-preview   # one
```

The favicon is `site/favicon.svg`: the M of the wordmark, from Archivo at weight 900, width 125.
