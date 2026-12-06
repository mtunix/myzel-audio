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

// Listening demos (tools/demos/README.md): every version of a demo plays at once, all but one muted,
// so switching is instant and lands on the same beat. One demo plays at a time; one volume, kept
// across visits, sets them all.
(function () {
    const blocks = document.querySelectorAll(".listen[data-demo]");
    const Context = window.AudioContext || window.webkitAudioContext;
    if (!blocks.length || !Context)
        return;

    const playIcon = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M4 2.5v11l9.5-5.5z"/></svg>';
    const pauseIcon = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3.5 2.5h3v11h-3zM9.5 2.5h3v11h-3z"/></svg>';
    const speakerIcon = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M2 6h2.5L8 3v10L4.5 10H2z"/><path d="M10.5 5.5a3.5 3.5 0 0 1 0 5M12.3 3.5a6.3 6.3 0 0 1 0 9" fill="none" stroke="currentColor" stroke-width="1.3" stroke-linecap="round"/></svg>';
    const clock = (s) => Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0");
    const volumeKey = "myzel-demo-volume";
    let context = null;
    let master = null;
    let current = null;
    let volume = 0.8;
    const volumeSliders = [];
    try {
        const stored = parseFloat(localStorage.getItem(volumeKey));
        if (stored >= 0 && stored <= 1)
            volume = stored;
    } catch (e) {}

    // Squared, so the slider's travel follows loudness rather than amplitude.
    const volumeGain = () => volume * volume;

    function audio() {
        if (!context) {
            context = new Context();
            master = context.createGain();
            master.gain.value = volumeGain();
            master.connect(context.destination);
        }
        context.resume();
        return context;
    }

    function setVolume(v, from) {
        volume = v;
        volumeSliders.forEach((s) => {
            if (s !== from)
                s.value = String(Math.round(v * 100));
        });
        if (master)
            master.gain.setTargetAtTime(volumeGain(), context.currentTime, 0.015);
        try {
            localStorage.setItem(volumeKey, String(v));
        } catch (e) {}
    }

    function element(tag, className, text) {
        const e = document.createElement(tag);
        if (className)
            e.className = className;
        if (text)
            e.textContent = text;
        return e;
    }

    function setUp(block, demo) {
        const state = { buffers: null, sources: [], gains: [], selected: 0, offset: 0, startedAt: 0, playing: false, seconds: demo.seconds };

        const head = element("p", "listen-head");
        head.append(element("span", "listen-kind", "Listen"), demo.title);

        const versions = element("div", "versions");
        versions.setAttribute("role", "group");
        versions.setAttribute("aria-label", "Version");
        const buttons = demo.versions.map((v, i) => {
            const b = element("button", "", v.label);
            b.type = "button";
            b.setAttribute("aria-pressed", String(i === 0));
            b.addEventListener("click", () => select(i));
            versions.append(b);
            return b;
        });

        const transport = element("div", "transport");
        const play = element("button", "play");
        play.type = "button";
        const seek = element("input");
        seek.type = "range";
        seek.min = "0";
        seek.max = "1000";
        seek.value = "0";
        seek.setAttribute("aria-label", "Position");
        const time = element("span", "clock");
        const level = element("label", "volume");
        level.innerHTML = speakerIcon;
        const levelSlider = element("input");
        levelSlider.type = "range";
        levelSlider.min = "0";
        levelSlider.max = "100";
        levelSlider.value = String(Math.round(volume * 100));
        levelSlider.setAttribute("aria-label", "Volume");
        levelSlider.addEventListener("input", () => setVolume(Number(levelSlider.value) / 100, levelSlider));
        volumeSliders.push(levelSlider);
        level.append(levelSlider);
        transport.append(play, seek, time, level);

        const note = element("p", "listen-note");
        note.setAttribute("aria-live", "polite");
        block.append(head, versions, transport, note, element("p", "credit", demo.credit));

        // While the timeline is held, playback carries on and the thumb stays where the user put it;
        // the jump happens on release.
        let held = false;
        let scrubTo = null;

        function position() {
            if (!state.playing)
                return state.offset;
            // Sources start 50 ms after the click, so the elapsed time is briefly negative.
            return Math.max(0, context.currentTime - state.startedAt) % state.seconds;
        }

        function show() {
            const p = scrubTo !== null ? scrubTo : position();
            if (!held && scrubTo === null)
                seek.value = String(Math.round((p / state.seconds) * 1000));
            time.textContent = clock(p) + " / " + clock(state.seconds);
            // Replacing the icon under a pressed mouse swallows the click, so only touch it on a change.
            const label = state.playing ? "Pause" : "Play";
            if (play.getAttribute("aria-label") !== label) {
                play.innerHTML = state.playing ? pauseIcon : playIcon;
                play.setAttribute("aria-label", label);
            }
            note.textContent = demo.versions[state.selected].note || "";
        }

        function tick() {
            if (!state.playing)
                return;
            show();
            requestAnimationFrame(tick);
        }

        function start() {
            if (current && current !== controls)
                current.pause();
            current = controls;
            const when = context.currentTime + 0.05;
            state.sources = state.buffers.map((buffer, i) => {
                const source = context.createBufferSource();
                const gain = context.createGain();
                source.buffer = buffer;
                source.loop = true;
                source.loopEnd = state.seconds;
                gain.gain.value = i === state.selected ? 1 : 0;
                source.connect(gain).connect(master);
                source.start(when, state.offset);
                state.gains[i] = gain;
                return source;
            });
            state.startedAt = when - state.offset;
            state.playing = true;
            tick();
        }

        function pause() {
            if (!state.playing)
                return;
            state.offset = position();
            state.sources.forEach((s) => s.stop());
            state.sources = [];
            state.playing = false;
            show();
        }

        function select(i) {
            state.selected = i;
            buttons.forEach((b, j) => b.setAttribute("aria-pressed", String(j === i)));
            if (state.playing)
                state.gains.forEach((g, j) => g.gain.setTargetAtTime(j === i ? 1 : 0, context.currentTime, 0.01));
            show();
        }

        function load() {
            play.disabled = true;
            play.classList.add("loading");
            return Promise.all(demo.versions.map((v) =>
                fetch(v.file)
                    .then((r) => (r.ok ? r.arrayBuffer() : Promise.reject(r.status)))
                    .then((data) => context.decodeAudioData(data))))
                .then((buffers) => {
                    state.buffers = buffers;
                    state.seconds = Math.min(state.seconds, ...buffers.map((b) => b.duration));
                })
                .finally(() => {
                    play.disabled = false;
                    play.classList.remove("loading");
                });
        }

        play.addEventListener("click", () => {
            if (state.playing)
                return pause();
            audio();
            (state.buffers ? Promise.resolve() : load())
                .then(() => {
                    if (!state.playing)
                        start();
                })
                .catch(() => { note.textContent = "The audio could not be loaded."; });
        });

        function commitSeek() {
            if (scrubTo === null)
                return;
            const to = scrubTo % state.seconds;
            scrubTo = null;
            if (state.playing) {
                pause();
                state.offset = to;
                start();
            } else {
                state.offset = to;
            }
            show();
        }

        seek.addEventListener("pointerdown", () => { held = true; });
        seek.addEventListener("input", () => {
            scrubTo = (Number(seek.value) / 1000) * state.seconds;
            show();
        });
        // Browsers disagree on whether change or pointerup comes first; whichever does commits.
        seek.addEventListener("change", commitSeek);
        ["pointerup", "pointercancel"].forEach((type) => seek.addEventListener(type, () => {
            held = false;
            commitSeek();
        }));

        const controls = { pause };
        show();
        block.hidden = false;
    }

    fetch("audio/demos.json")
        .then((r) => (r.ok ? r.json() : Promise.reject(r.status)))
        .then((demos) => blocks.forEach((block) => {
            const demo = demos[block.dataset.demo];
            if (demo)
                setUp(block, demo);
        }))
        .catch(() => {});
})();
