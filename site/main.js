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
// so switching is instant and lands on the same beat. One demo plays at a time.
(function () {
    const blocks = document.querySelectorAll(".listen[data-demo]");
    const Context = window.AudioContext || window.webkitAudioContext;
    if (!blocks.length || !Context)
        return;

    const playIcon = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M4 2.5v11l9.5-5.5z"/></svg>';
    const pauseIcon = '<svg viewBox="0 0 16 16" aria-hidden="true"><path d="M3.5 2.5h3v11h-3zM9.5 2.5h3v11h-3z"/></svg>';
    const clock = (s) => Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0");
    let context = null;
    let current = null;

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
        transport.append(play, seek, time);

        const note = element("p", "listen-note");
        note.setAttribute("aria-live", "polite");
        block.append(head, versions, transport, note, element("p", "credit", demo.credit));

        function position() {
            if (!state.playing)
                return state.offset;
            return (context.currentTime - state.startedAt) % state.seconds;
        }

        function show() {
            const p = position();
            seek.value = String(Math.round((p / state.seconds) * 1000));
            time.textContent = clock(p) + " / " + clock(state.seconds);
            play.innerHTML = state.playing ? pauseIcon : playIcon;
            play.setAttribute("aria-label", state.playing ? "Pause" : "Play");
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
                source.connect(gain).connect(context.destination);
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
            context = context || new Context();
            context.resume();
            (state.buffers ? Promise.resolve() : load())
                .then(start)
                .catch(() => { note.textContent = "The audio could not be loaded."; });
        });

        seek.addEventListener("input", () => {
            const wasPlaying = state.playing;
            pause();
            state.offset = (Number(seek.value) / 1000) * state.seconds;
            if (wasPlaying)
                start();
            show();
        });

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
