"""Source guards: a password field is a password text input, never "no text input".

A user could not log in: Shift-symbols such as # never reached the password. The classic rule
(allowLanguageTextInput(false) for a password, to keep the IME out) only detached the IME on
Win32, where WM_CHAR still typed. On the SDL window it stopped SDL text input altogether, so the
password got the key-down pass's characters made from keycodes: '3' for '#', and nothing right
past ASCII (a UK layout's pound sign, accented letters, dead keys, compose).
  SDL-START   LLWindowSDL starts a password as SDL text input with the hidden-password type
              (SDL_StartTextInputWithProperties, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN), restarts
              it on every mode change (SDL fixes the type at start) and when text input moves to
              another window (setTextInputWindow); a password keeps its preeditor (its own focus
              loss must not be ignored).
  CHAR-PASS   the key-down character pass runs only with text input Off (type-ahead outside text
              fields); with Password on it would type each character twice.
"""
import re

NAME = "password-text-input"
STAGE = "source"
DESCRIPTION = "the SDL window starts password fields as password text input (restarted on mode change), key-down char pass only with Off"
GUARDS = ("Shift-symbols and non-ASCII characters never reaching password fields (login failed): the SDL window "
          "stopped text input for passwords and typed keycodes instead.")

SDL = "indra/llwindow/llwindowsdl.cpp"


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8") as f:
        return _strip_comments(f.read())


def _function(text, signature):
    """The body of the function whose definition starts with signature (brace matched)."""
    at = text.find(signature)
    if at < 0:
        return ""
    start = text.index("{", at)
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    return ""


def run(ctx, result):
    bad = []
    sdl = _read(ctx, SDL)

    # SDL-START
    start = _function(sdl, "void LLWindowSDL::startTextInput(")
    if not start:
        bad.append("SDL-START: LLWindowSDL::startTextInput is missing")
    else:
        # (stopTextInput wraps SDL_StopTextInput with the session's screen keyboard hint, #1800)
        stop = _function(sdl, "void LLWindowSDL::stopTextInput(")
        if (not start.find("stopTextInput(") < start.find("SDL_StartTextInputWithProperties(") or "stopTextInput(" not in start
                or "SDL_StopTextInput(window)" not in stop):
            bad.append("SDL-START: startTextInput must stop text input before starting it with the new type")
        if not re.search(r"SDL_SetNumberProperty\(props, SDL_PROP_TEXTINPUT_TYPE_NUMBER, SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN\)", start):
            bad.append("SDL-START: a password must start as SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN")
        pw = start[start.find("ETextInputMode::Password"):]
        if "ETextInputMode::Password" not in start or "SDL_StartTextInputWithProperties(window, props)" not in pw:
            bad.append("SDL-START: Password mode must start text input with SDL_StartTextInputWithProperties")
    mode = _function(sdl, "void LLWindowSDL::setTextInputMode(")
    if "startTextInput(" not in mode or "SDL_StopTextInput(" in mode or "SDL_StartTextInput(" in mode:
        bad.append("SDL-START: setTextInputMode must (re)start text input through startTextInput only")
    if not re.search(r"mPreeditor = \(mode != ETextInputMode::Off \? preeditor : nullptr\)", mode):
        bad.append("SDL-START: a password must keep its preeditor (Off alone clears it)")
    tiw = _function(sdl, "void LLWindowSDL::setTextInputWindow(")
    if "startTextInput(next)" not in tiw or "SDL_StartTextInput(" in tiw:
        bad.append("SDL-START: setTextInputWindow must restart text input with the mode (startTextInput), "
                   "or a password becomes plain text in a pop-out")

    # CHAR-PASS
    keydown = sdl[sdl.find("case SDL_EVENT_KEY_DOWN:"):sdl.find("case SDL_EVENT_KEY_UP:")]
    if not re.search(r"mKeyVirtualKey == SDLK_RETURN\s*\|\|\s*\(mTextInputMode == ETextInputMode::Off && !ctrl_shortcut && types_char\)",
                     keydown):
        bad.append("CHAR-PASS: the key-down character pass must run only with text input Off "
                   "(a password has it on: doubled characters)")
    if "SDL_GetKeyFromScancode(event.key.scancode, event.key.mod, false)" not in keydown:
        bad.append("CHAR-PASS: the type-ahead pass must keep the layout's shifted ASCII (SDL_GetKeyFromScancode)")

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "SDL password text input started with the password type; key-down char pass only with text input Off"
