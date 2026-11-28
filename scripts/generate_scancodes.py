"""Regenerate CySlyn scancode tables from a local SDL3 source tree (no network).

Writes:
  include/cyslyn/events/ScancodeList.inl  X-macro list (enumerator, USB HID value, stable name)
  tests/ScancodeParityTable.inl           CySlyn <-> SDL_Scancode pairs for the parity regression

Usage: python scripts/generate_scancodes.py --sdl3 ../third_party/SDL3
"""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

WORDS = {
    'RETURN': 'Return', 'ESCAPE': 'Escape', 'BACKSPACE': 'Backspace', 'TAB': 'Tab', 'SPACE': 'Space',
    'MINUS': 'Minus', 'EQUALS': 'Equals', 'LEFTBRACKET': 'LeftBracket', 'RIGHTBRACKET': 'RightBracket',
    'BACKSLASH': 'Backslash', 'NONUSHASH': 'NonUsHash', 'SEMICOLON': 'Semicolon', 'APOSTROPHE': 'Apostrophe',
    'GRAVE': 'Grave', 'COMMA': 'Comma', 'PERIOD': 'Period', 'SLASH': 'Slash', 'CAPSLOCK': 'CapsLock',
    'PRINTSCREEN': 'PrintScreen', 'SCROLLLOCK': 'ScrollLock', 'PAUSE': 'Pause', 'INSERT': 'Insert',
    'HOME': 'Home', 'PAGEUP': 'PageUp', 'DELETE': 'Delete', 'END': 'End', 'PAGEDOWN': 'PageDown',
    'RIGHT': 'Right', 'LEFT': 'Left', 'DOWN': 'Down', 'UP': 'Up', 'NUMLOCKCLEAR': 'NumLockClear',
    'DIVIDE': 'Divide', 'MULTIPLY': 'Multiply', 'PLUS': 'Plus', 'ENTER': 'Enter',
    'NONUSBACKSLASH': 'NonUsBackslash', 'APPLICATION': 'Application', 'POWER': 'Power', 'EXECUTE': 'Execute',
    'HELP': 'Help', 'MENU': 'Menu', 'SELECT': 'Select', 'STOP': 'Stop', 'AGAIN': 'Again', 'UNDO': 'Undo',
    'CUT': 'Cut', 'COPY': 'Copy', 'PASTE': 'Paste', 'FIND': 'Find', 'MUTE': 'Mute', 'VOLUMEUP': 'VolumeUp',
    'VOLUMEDOWN': 'VolumeDown', 'LOCKINGCAPSLOCK': 'LockingCapsLock', 'LOCKINGNUMLOCK': 'LockingNumLock',
    'LOCKINGSCROLLLOCK': 'LockingScrollLock', 'EQUALSAS400': 'EqualsAs400', 'ALTERASE': 'AltErase',
    'SYSREQ': 'SysReq', 'CANCEL': 'Cancel', 'CLEAR': 'Clear', 'PRIOR': 'Prior', 'RETURN2': 'Return2',
    'SEPARATOR': 'Separator', 'OUT': 'Out', 'OPER': 'Oper', 'CLEARAGAIN': 'ClearAgain', 'CRSEL': 'CrSel',
    'EXSEL': 'ExSel', 'THOUSANDSSEPARATOR': 'ThousandsSeparator', 'DECIMALSEPARATOR': 'DecimalSeparator',
    'CURRENCYUNIT': 'CurrencyUnit', 'CURRENCYSUBUNIT': 'CurrencySubunit', 'LEFTPAREN': 'LeftParen',
    'RIGHTPAREN': 'RightParen', 'LEFTBRACE': 'LeftBrace', 'RIGHTBRACE': 'RightBrace', 'XOR': 'Xor',
    'PERCENT': 'Percent', 'LESS': 'Less', 'GREATER': 'Greater', 'AMPERSAND': 'Ampersand',
    'DBLAMPERSAND': 'DoubleAmpersand', 'VERTICALBAR': 'VerticalBar', 'DBLVERTICALBAR': 'DoubleVerticalBar',
    'COLON': 'Colon', 'HASH': 'Hash', 'AT': 'At', 'EXCLAM': 'Exclam', 'MEMSTORE': 'MemStore',
    'MEMRECALL': 'MemRecall', 'MEMCLEAR': 'MemClear', 'MEMADD': 'MemAdd', 'MEMSUBTRACT': 'MemSubtract',
    'MEMMULTIPLY': 'MemMultiply', 'MEMDIVIDE': 'MemDivide', 'PLUSMINUS': 'PlusMinus', 'CLEARENTRY': 'ClearEntry',
    'BINARY': 'Binary', 'OCTAL': 'Octal', 'DECIMAL': 'Decimal', 'HEXADECIMAL': 'Hexadecimal',
    'LCTRL': 'LeftCtrl', 'LSHIFT': 'LeftShift', 'LALT': 'LeftAlt', 'LGUI': 'LeftGui', 'RCTRL': 'RightCtrl',
    'RSHIFT': 'RightShift', 'RALT': 'RightAlt', 'RGUI': 'RightGui', 'MODE': 'Mode', 'SLEEP': 'Sleep',
    'WAKE': 'Wake', 'SOFTLEFT': 'SoftLeft', 'SOFTRIGHT': 'SoftRight', 'CALL': 'Call', 'ENDCALL': 'EndCall',
    'UNKNOWN': 'Unknown', 'INCREMENT': 'Increment', 'DECREMENT': 'Decrement', 'PLAY': 'Play',
    'RECORD': 'Record', 'FAST': 'Fast', 'FORWARD': 'Forward', 'REWIND': 'Rewind', 'NEXT': 'Next',
    'TRACK': 'Track', 'PREVIOUS': 'Previous', 'EJECT': 'Eject', 'NEW': 'New', 'OPEN': 'Open',
    'CLOSE': 'Close', 'EXIT': 'Exit', 'SAVE': 'Save', 'PRINT': 'Print', 'PROPERTIES': 'Properties',
    'SEARCH': 'Search', 'BACK': 'Back', 'REFRESH': 'Refresh', 'BOOKMARKS': 'Bookmarks', 'CHANNEL': 'Channel',
    'MEDIA': 'Media', 'AC': 'Ac',
}


def enumerator(name: str) -> str:
    if name.isdigit():
        return 'Digit' + name
    if re.fullmatch(r'[A-Z]|F[0-9]+', name):
        return name
    match = re.fullmatch(r'(INTERNATIONAL|LANG)([0-9])', name)
    if match:
        return match.group(1).capitalize() + match.group(2)
    if name.startswith('KP_'):
        rest = name[3:]
        if rest.isdigit() or re.fullmatch(r'[A-F]', rest):
            return 'Keypad' + rest
        return 'Keypad' + ''.join(WORDS[w] for w in rest.split('_'))
    return ''.join(WORDS[w] for w in name.split('_'))


def c_string(text: str) -> str:
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdl3', type=Path, required=True, help='Local SDL3 source tree')
    args = parser.parse_args()
    header = (args.sdl3 / 'include/SDL3/SDL_scancode.h').read_text(encoding='utf-8')
    keymap = (args.sdl3 / 'src/events/SDL_keymap.c').read_text(encoding='utf-8')
    # Only real enumerators: SDL keeps a few HID usages commented out (LOCKING*), which CySlyn mirrors exactly.
    live = '\n'.join(line for line in header.splitlines() if not line.lstrip().startswith('/*'))
    items = [(n, int(v)) for n, v in re.findall(r'SDL_SCANCODE_([A-Z0-9_]+) = ([0-9]+)', live)
             if n not in ('RESERVED', 'COUNT')]
    block = keymap[keymap.index('static const char *SDL_scancode_names'):]
    block = block[:block.index('};')]
    names = {}
    for line in block.splitlines():
        match = re.match(r'\s*/\* (\d+) \*/ (NULL|"(.*)"),?\s*$', line)
        if match:
            raw = match.group(3)
            names[int(match.group(1))] = None if raw is None else raw.encode().decode('unicode_escape')
    enumerators = [enumerator(n) for n, _ in items]
    assert len(set(enumerators)) == len(enumerators), 'duplicate enumerator'
    lines = ['// Generated from SDL 3.4.2 SDL_scancode.h / SDL_keymap.c (zlib licence, see third_party/licenses).',
             '// USB HID Usage Page 0x07 values (4..231) plus SDL mobile/media extensions (>= 257).',
             '// Do not edit by hand: regenerate with scripts/generate_scancodes.py.',
             '// CYSLYN_SCANCODE_X(Enumerator, Value, StableEnglishName)']
    for (n, v), e in zip(items, enumerators):
        lines.append(f'CYSLYN_SCANCODE_X({e}, {v}, {c_string(names.get(v) or "")})')
    (ROOT / 'include/cyslyn/events/ScancodeList.inl').write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    parity = ['// Generated by scripts/generate_scancodes.py: CySlyn Scancode <-> SDL_Scancode pairs.']
    parity += [f'CYSLYN_PARITY_X({e}, SDL_SCANCODE_{n})' for (n, _), e in zip(items, enumerators)]
    (ROOT / 'tests/ScancodeParityTable.inl').write_text('\n'.join(parity) + '\n', encoding='utf-8', newline='\n')
    print(f'{len(items)} scancodes, {sum(1 for _, v in items if names.get(v))} named')


if __name__ == '__main__':
    main()
