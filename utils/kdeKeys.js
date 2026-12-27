.pragma library

// The keys the shell's shortcuts start with on KDE Plasma, by the name the shortcut has, as Qt writes
// them. Where it could be done they are the ones of the Hyprland config (kb* in hypr/variables.lua).
// They can be changed in System Settings, under Shortcuts > Novae, and ones with no keys here are only
// there for that. A shortcut that is not here is not offered on KDE: what it does needs Hyprland, or KDE
// has its own for it (Alt+Tab)
const defaults = {
    launcher: ["Meta"],
    overview: ["Meta+Tab"],
    dashboard: ["Meta+A"],
    sidebar: ["Meta+N"],
    utilities: ["Meta+Shift+U"],
    session: ["Ctrl+Alt+Del"],
    nexus: ["Meta+I"],
    showall: ["Meta+K"],
    notepadPopout: ["Meta+Shift+N"],
    todoPopout: ["Meta+Shift+T"],
    clipboard: ["Meta+V"],
    emoji: ["Meta+."],
    lock: ["Meta+L"],
    forceQuit: ["Ctrl+Alt+Esc"],
    tray: [],
    timer: [],

    screenshot: ["Print", "Meta+Shift+Alt+S"],
    screenshotFreeze: ["Meta+Shift+S"],
    ocr: ["Meta+Shift+O"],

    clearNotifs: ["Ctrl+Alt+C"],
    toggleDnd: ["Meta+Shift+D"],
    toggleWifi: [],
    toggleBluetooth: [],
    toggleGameMode: [],
    toggleNightLight: [],
    toggleDarkMode: [],
    toggleLiveWallpaper: [],
    toggleVpn: [],
    cycleKeepAwake: [],

    volumeUp: ["Volume Up"],
    volumeDown: ["Volume Down"],
    volumeMute: ["Volume Mute", "Meta+Shift+M"],
    toggleMic: ["Microphone Mute"],
    brightnessUp: ["Monitor Brightness Up"],
    brightnessDown: ["Monitor Brightness Down"],
    mediaToggle: ["Media Play", "Media Pause", "Toggle Media Play/Pause", "Meta+Ctrl+Space"],
    mediaNext: ["Media Next", "Meta+Ctrl+="],
    mediaPrev: ["Media Previous", "Meta+Ctrl+-"],
    mediaStop: ["Media Stop", "Meta+Ctrl+Backspace"]
};

const repeating = ["volumeUp", "volumeDown", "brightnessUp", "brightnessDown"];

// Whatever is not in Hyprland's words, like "SUPER + SHIFT + M", is left as it is
function fromHyprland(keys) {
    const names = {
        SUPER: "Meta",
        CTRL: "Ctrl",
        ALT: "Alt",
        SHIFT: "Shift"
    };
    return keys.split(/\s*\+\s*/).map(k => names[k.toUpperCase()] ?? k).join("+");
}
