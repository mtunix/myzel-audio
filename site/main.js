// Point each download card at the latest release's installer; without a release (or offline) the
// cards keep their link to the releases page.
(function () {
    const ua = navigator.userAgent;
    const mine = /Windows/.test(ua) ? "windows" : /Mac OS X|Macintosh/.test(ua) ? "mac" : /Linux|X11/.test(ua) ? "linux" : null;
    const cards = document.querySelectorAll(".system");
    cards.forEach((card) => card.classList.toggle("mine", card.dataset.os === mine));

    fetch("https://api.github.com/repos/mtunix/myzel-audio/releases/latest", { headers: { Accept: "application/vnd.github+json" } })
        .then((r) => (r.ok ? r.json() : Promise.reject(r.status)))
        .then((release) => {
            cards.forEach((card) => {
                const asset = release.assets.find((a) => a.name.endsWith(card.dataset.asset));
                if (asset)
                    card.href = asset.browser_download_url;
            });
            const version = (release.tag_name || "").replace(/^release-/, "");
            if (version)
                document.querySelector("[data-version]").textContent = "· " + version;
        })
        .catch(() => {});
})();

// Light/dark switch for the tools, whose editors come in both themes.
document.querySelectorAll(".theme-switch").forEach((group) => {
    const img = group.closest(".plugin").querySelector("img");
    const buttons = group.querySelectorAll("button");
    buttons.forEach((button) => {
        new Image().src = button.dataset.shot;
        button.addEventListener("click", () => {
            img.src = button.dataset.shot;
            buttons.forEach((b) => b.setAttribute("aria-pressed", String(b === button)));
        });
    });
    group.hidden = false;
});
