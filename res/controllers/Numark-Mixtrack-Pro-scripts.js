// Numark Mixtrack Pro (2010). For both printed versions of the panel: the one
// with EQ KILL, VIEW and TICK, and the one with HOT CUE and DELETE. They send
// the same notes; set useHotCues below to true for the second one.
//
// Based on the mappings by Matteo <matteo@magm3.com> (2010), James Ralston (2011)
// and Darío José Freije <dario2004@gmail.com> (2012).
//
// SCRATCH
//   Press:              switch the jog wheel between scratching and nudging the
//                       tempo while the deck plays. Same as "scratch" on screen.
//   Hold + jog wheel:   skip through the song in whole bars. The faster the
//                       wheel turns, the further each skip goes.
// Jog wheel
//   Playing, light on:  touch the top to scratch; the edge nudges the tempo.
//   Playing, light off: nudges the tempo, for mixing by hand.
//   Paused:             touch the top to find a spot by ear.
// BROWSE
//   Turn:               move through the list that is lit, FOLDER or FILE.
//   Press:              open the folder, or load the song on the free deck.
//   BACK:               go back to the folders, then up a level.

// eslint-disable-next-line no-var
var NumarkMixTrackPro = {};

NumarkMixTrackPro.useHotCues = false;

// Jog wheel messages in one turn of the wheel; lower scratches faster.
NumarkMixTrackPro.ticksPerTurn = 600;
// Hold SCRATCH: this many skips in one turn. How far each goes depends on how
// quickly it follows the last one (milliseconds, beats).
NumarkMixTrackPro.skipsPerTurn = 12;
NumarkMixTrackPro.skipSizes = [[70, 32], [130, 16], [Infinity, 4]];
// A wheel that was let go counts as stopped after this many milliseconds.
NumarkMixTrackPro.coastTime = 30;

NumarkMixTrackPro.focus = {none: 0, sidebar: 2, tracks: 3, searchMenu: 6};
NumarkMixTrackPro.firstLight = 0x30;
NumarkMixTrackPro.lastLight = 0x73;

NumarkMixTrackPro.init = function() {
    this.connections = [];
    this.decks = {};
    this.lastEffectStep = 0;
    this.allLightsOff();

    this.addDeck(1, {
        play: 0x3b, cue: 0x33, sync: 0x40, stutter: 0x4a, pfl: 0x65, keylock: 0x51, effect: 0x63,
        scratch: 0x48, pitchCentre: 0x70, loopMode: 0x61, loopIn: 0x53, loopOut: 0x54, reloop: 0x55,
        pads: [0x5a, 0x5b, 0x5c],
    });
    this.addDeck(2, {
        play: 0x42, cue: 0x3c, sync: 0x47, stutter: 0x4c, pfl: 0x66, keylock: 0x52, effect: 0x64,
        scratch: 0x50, pitchCentre: 0x71, loopMode: 0x62, loopIn: 0x56, loopOut: 0x57, reloop: 0x58,
        pads: [0x5e, 0x5f, 0x60],
    });

    if (!this.useHotCues) {
        this.light("[Skin]", "show_maximized_library", 0x59);
        this.light("[Channel1]", "quantize", 0x5d);
    }
    this.connect("[Library]", "focused_widget", (value) => {
        this.setLight(0x73, value === this.focus.sidebar);
        this.setLight(0x72, value !== this.focus.sidebar);
    });
};

NumarkMixTrackPro.shutdown = function() {
    this.connections.forEach((connection) => connection.disconnect());
    this.connections = [];
    Object.values(this.decks).forEach((deck) => this.stopScratch(deck));
    this.allLightsOff();
};

NumarkMixTrackPro.addDeck = function(number, notes) {
    const group = `[Channel${number}]`;
    const deck = {
        number: number,
        group: group,
        notes: notes,
        autoLoop: true,
        touched: false,
        scratching: false,
        coastTimer: 0,
        lastTick: 0,
        lastDirection: 0,
        scratchHeld: false,
        usedWhileHeld: false,
        skipTicks: 0,
        lastSkip: 0,
    };
    this.decks[group] = deck;

    this.light(group, "play_indicator", notes.play);
    this.light(group, "cue_indicator", notes.cue);
    this.light(group, "sync_enabled", notes.sync);
    this.light(group, "beat_active", notes.stutter);
    this.light(group, "pfl", notes.pfl);
    this.light(group, "keylock", notes.keylock);
    this.light(group, "jog_scratch_enabled", notes.scratch);
    this.light(`[EffectRack1_EffectUnit${number}]`, `group_${group}_enable`, notes.effect);
    this.connect(group, "rate", (value) => this.setLight(notes.pitchCentre, Math.abs(value) < 0.005));
    // With a finger on the wheel, starting the deck or switching the mode counts
    // at once instead of from the next touch.
    ["play", "jog_scratch_enabled"].forEach((key) => this.connect(group, key, () => this.updateScratch(deck)));
    ["loop_enabled", "loop_start_position", "loop_end_position"].forEach((key) =>
        this.connect(group, key, () => this.showLoop(deck)));
    if (this.useHotCues) {
        notes.pads.forEach((note, i) => this.light(group, `hotcue_${i + 1}_status`, note));
    } else {
        notes.pads.forEach((note, i) =>
            this.light(`[EqualizerRack1_${group}_Effect1]`, `button_parameter${i + 1}`, note));
    }

    engine.softTakeover(group, "rate", true);
};

// Lights

NumarkMixTrackPro.setLight = function(note, on) {
    midi.sendShortMsg(0x90, note, on ? 0x64 : 0x00);
};

NumarkMixTrackPro.allLightsOff = function() {
    for (let note = this.firstLight; note <= this.lastLight; note++) {
        this.setLight(note, false);
    }
};

NumarkMixTrackPro.connect = function(group, key, callback) {
    const connection = engine.makeConnection(group, key, callback);
    if (connection) {
        this.connections.push(connection);
        connection.trigger();
    }
};

NumarkMixTrackPro.light = function(group, key, note) {
    this.connect(group, key, (value) => this.setLight(note, value > 0));
};

// Transport

NumarkMixTrackPro.toggle = function(group, key) {
    engine.setValue(group, key, engine.getValue(group, key) > 0 ? 0 : 1);
};

NumarkMixTrackPro.play = function(_channel, _control, value, _status, group) {
    if (value) {
        this.toggle(group, "play");
    }
};

NumarkMixTrackPro.sync = function(_channel, _control, value, _status, group) {
    if (value) {
        this.toggle(group, "sync_enabled");
    }
};

// Up on the fader is up on the screen, and slower, as printed next to it.
NumarkMixTrackPro.pitch = function(_channel, _control, value, _status, group) {
    engine.setValue(group, "rate", value < 64 ? (value - 64) / 64 : (value - 64) / 63);
};

// EQ KILL (or HOT CUE), VIEW and TICK

NumarkMixTrackPro.pad = function(_channel, control, value, _status, group) {
    const index = this.decks[group].notes.pads.indexOf(control);
    if (this.useHotCues) {
        const key = this.deletePressed ? "clear" : "activate";
        engine.setValue(group, `hotcue_${index + 1}_${key}`, value ? 1 : 0);
    } else if (value) {
        this.toggle(`[EqualizerRack1_${group}_Effect1]`, `button_parameter${index + 1}`);
    }
};

NumarkMixTrackPro.viewOrTick = function(_channel, _control, value, _status, group) {
    if (this.useHotCues) {
        this.deletePressed = value > 0;
    } else if (value && group === "[Channel1]") {
        this.toggle("[Skin]", "show_maximized_library");
    } else if (value) {
        // Snap cues and loops to the beat, on both decks.
        const on = engine.getValue("[Channel1]", "quantize") > 0 ? 0 : 1;
        engine.setValue("[Channel1]", "quantize", on);
        engine.setValue("[Channel2]", "quantize", on);
    }
};

// Effects

NumarkMixTrackPro.effect = function(_channel, _control, value, _status, group) {
    if (!value) {
        return;
    }
    const unit = `EffectRack1_EffectUnit${this.decks[group].number}`;
    this.toggle(`[${unit}]`, `group_${group}_enable`);
    if (engine.getValue(`[${unit}]`, `group_${group}_enable`) > 0) {
        // Or the button would light up without anything to hear.
        engine.setValue(`[${unit}]`, "enabled", 1);
        engine.setValue(`[${unit}_Effect1]`, "enabled", 1);
    }
};

NumarkMixTrackPro.effectSelect = function(_channel, _control, value, _status, group) {
    // One effect at a time, however fast the knob turns.
    const now = Date.now();
    if (now - this.lastEffectStep > 120) {
        this.lastEffectStep = now;
        engine.setValue(group, "effect_selector", value < 64 ? 1 : -1);
    }
};

// Loops. With the MANUAL light on the buttons do what is printed in red.

NumarkMixTrackPro.showLoop = function(deck) {
    const enabled = engine.getValue(deck.group, "loop_enabled") > 0;
    const isSet = (key) => engine.getValue(deck.group, key) >= 0;
    this.setLight(deck.notes.loopMode, deck.autoLoop);
    this.setLight(deck.notes.loopIn, !deck.autoLoop && isSet("loop_start_position"));
    this.setLight(deck.notes.loopOut, deck.autoLoop ? enabled : isSet("loop_end_position"));
    this.setLight(deck.notes.reloop, !deck.autoLoop && enabled);
};

NumarkMixTrackPro.loopMode = function(_channel, _control, value, _status, group) {
    if (value) {
        const deck = this.decks[group];
        deck.autoLoop = !deck.autoLoop;
        this.showLoop(deck);
    }
};

NumarkMixTrackPro.loopIn = function(_channel, _control, value, _status, group) {
    engine.setValue(group, this.decks[group].autoLoop ? "loop_halve" : "loop_in", value ? 1 : 0);
};

NumarkMixTrackPro.loopOut = function(_channel, _control, value, _status, group) {
    if (!this.decks[group].autoLoop) {
        engine.setValue(group, "loop_out", value ? 1 : 0);
    } else if (value) {
        const enabled = engine.getValue(group, "loop_enabled") > 0;
        engine.setValue(group, enabled ? "reloop_toggle" : "beatloop_4_activate", 1);
        engine.setValue(group, enabled ? "reloop_toggle" : "beatloop_4_activate", 0);
    }
};

NumarkMixTrackPro.reloop = function(_channel, _control, value, _status, group) {
    engine.setValue(group, this.decks[group].autoLoop ? "loop_double" : "reloop_toggle", value ? 1 : 0);
};

// Jog wheel

NumarkMixTrackPro.scratchButton = function(_channel, _control, value, _status, group) {
    const deck = this.decks[group];
    if (value) {
        deck.scratchHeld = true;
        deck.usedWhileHeld = false;
        deck.skipTicks = 0;
        this.stopScratch(deck);
    } else if (deck.scratchHeld) {
        deck.scratchHeld = false;
        if (!deck.usedWhileHeld) {
            this.toggle(group, "jog_scratch_enabled");
        }
        this.updateScratch(deck);
    }
};

NumarkMixTrackPro.wheelTouch = function(_channel, _control, value, _status, group) {
    const deck = this.decks[group];
    deck.touched = value > 0;
    if (deck.touched) {
        this.updateScratch(deck);
    } else if (deck.scratching) {
        // A backspin runs on until the wheel stops. Forward, the song has to
        // pick up at once, or it would be late for the mix.
        const spinning = Date.now() - deck.lastTick < this.coastTime;
        const playing = engine.getValue(group, "play") > 0;
        if (spinning && (!playing || deck.lastDirection < 0)) {
            this.coast(deck);
        } else {
            this.stopScratch(deck);
        }
    }
};

NumarkMixTrackPro.wheelTurn = function(_channel, _control, value, _status, group) {
    const deck = this.decks[group];
    const ticks = value < 64 ? value : value - 128;
    deck.lastTick = Date.now();
    deck.lastDirection = Math.sign(ticks);

    if (deck.scratchHeld) {
        this.skip(deck, ticks);
    } else if (deck.scratching) {
        engine.scratchTick(deck.number, ticks);
        if (!deck.touched) {
            this.coast(deck);
        }
    } else if (engine.getValue(group, "play") > 0) {
        // Nudge the tempo: gentle, and flattening out when the wheel spins fast.
        engine.setValue(group, "jog", Math.sign(ticks) * 2 * Math.sqrt(Math.abs(ticks) / 10.4));
    } else {
        engine.setValue(group, "jog", ticks * 0.1);
    }
};

NumarkMixTrackPro.updateScratch = function(deck) {
    if (!deck.touched || deck.scratchHeld) {
        return;
    }
    if (engine.getValue(deck.group, "play") > 0 && !(engine.getValue(deck.group, "jog_scratch_enabled") > 0)) {
        this.stopScratch(deck);
    } else if (!deck.scratching || deck.coastTimer) {
        this.startScratch(deck);
    }
};

NumarkMixTrackPro.startScratch = function(deck) {
    this.stopCoasting(deck);
    deck.scratching = true;
    engine.scratchEnable(deck.number, this.ticksPerTurn, 100 / 3, 1 / 8, 1 / 256);
};

NumarkMixTrackPro.stopScratch = function(deck) {
    this.stopCoasting(deck);
    if (deck.scratching) {
        deck.scratching = false;
        engine.scratchDisable(deck.number);
    }
};

NumarkMixTrackPro.coast = function(deck) {
    this.stopCoasting(deck);
    deck.coastTimer = engine.beginTimer(this.coastTime, () => {
        deck.coastTimer = 0;
        this.stopScratch(deck);
    }, true);
};

NumarkMixTrackPro.stopCoasting = function(deck) {
    if (deck.coastTimer) {
        engine.stopTimer(deck.coastTimer);
        deck.coastTimer = 0;
    }
};

NumarkMixTrackPro.skip = function(deck, ticks) {
    deck.usedWhileHeld = true;
    // Turning back starts a new skip right away.
    if (Math.sign(ticks) !== Math.sign(deck.skipTicks)) {
        deck.skipTicks = 0;
    }
    deck.skipTicks += ticks;
    if (Math.abs(deck.skipTicks) < this.ticksPerTurn / this.skipsPerTurn) {
        return;
    }
    const direction = Math.sign(deck.skipTicks);
    const now = Date.now();
    const size = this.skipSizes.find(([time]) => now - deck.lastSkip < time);
    deck.skipTicks = 0;
    deck.lastSkip = now;
    this.jump(deck.group, direction * size[1]);
};

NumarkMixTrackPro.jump = function(group, beats) {
    const duration = engine.getValue(group, "duration");
    if (duration <= 0) {
        return;
    }
    const bpm = engine.getValue(group, "file_bpm");
    const position = engine.getValue(group, "playposition");
    const target = position + beats * 60 / (bpm || 120) / duration;
    if (engine.getValue(group, "loop_enabled") > 0) {
        // Leave the loop, or the jump would move the loop along.
        engine.setValue(group, "reloop_toggle", 1);
        engine.setValue(group, "reloop_toggle", 0);
    }
    if (target <= 0) {
        engine.setValue(group, "playposition", 0);
    } else if (target < 0.995) {
        // Songs without a beat grid can't jump by beats.
        engine.setValue(group, bpm > 0 ? "beatjump" : "playposition", bpm > 0 ? beats : target);
    }
};

// Library

NumarkMixTrackPro.browse = function(_channel, _control, value) {
    const steps = value < 64 ? value : value - 128;
    const focus = engine.getValue("[Library]", "focused_widget");
    if (focus >= this.focus.sidebar && focus <= this.focus.searchMenu) {
        engine.setValue("[Library]", "MoveVertical", steps);
    } else {
        engine.setValue("[Library]", "focused_widget", this.focus.tracks);
        engine.setValue("[Playlist]", "SelectTrackKnob", steps);
    }
};

NumarkMixTrackPro.browsePress = function(_channel, _control, value) {
    if (!value) {
        return;
    }
    if (engine.getValue("[Library]", "focused_widget") === this.focus.none) {
        engine.setValue("[Playlist]", "LoadSelectedIntoFirstStopped", 1);
    } else {
        engine.setValue("[Library]", "GoToItem", 1);
    }
};

NumarkMixTrackPro.back = function(_channel, _control, value) {
    if (!value) {
        return;
    }
    if (engine.getValue("[Library]", "focused_widget") === this.focus.sidebar) {
        engine.setValue("[Library]", "MoveLeft", 1);
    } else {
        engine.setValue("[Library]", "focused_widget", this.focus.sidebar);
    }
};
