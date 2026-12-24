#!/usr/bin/env python3
"""check.py <dump> [update]: is this dump the one the port needs? In plain words, before anything is built."""
import sys
from pathlib import Path

sys.path.insert(0, '/port')
sys.path.insert(0, '/port/scripts')
import gerar  # noqa: E402
import prepare  # noqa: E402

gerar.LANG = 'en'


def program_only(folder):
    """eboot.bin, sce_module and sce_sys at 01.02 without EXEC: enough for the program, while the rest is still copying.
    Its param.sfo says "patch" when the update was applied, so gerar.identify takes it for the update alone."""
    sfo = prepare.read_sfo(folder / 'sce_sys/param.sfo') or {}
    if sfo.get('TITLE_ID') not in gerar.TITLES or sfo.get('APP_VER') != gerar.APP_VER or (folder / 'EXEC/WAD').is_dir():
        return False
    if not all((folder / 'sce_module' / n).is_file() for n in ('libc.prx', 'libSceFios2.prx')):
        return False
    try:
        prepare.parse_self(prepare.read_self(folder / 'eboot.bin'))
    except (ValueError, OSError):
        return False
    return True


def main():
    folder, given = Path(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else None
    if not given and program_only(folder):
        print('\nYour dump: the program files of the game, version 01.02, are here and readable. EXEC (the game data) is not here yet.')
        return 0
    game, update, lines, ok = gerar.identify(folder, given)
    print('\nYour dump:')
    for mark, text in lines:
        word = 'ok     ' if mark == gerar.OK else 'PROBLEM' if mark == gerar.ERROR else 'note   '
        print(f'  {word}  {text}')
    if game and game != folder:
        sys.exit(f'\nUse the folder inside it: {game.name} (the one with eboot.bin).')
    if update and not given:
        sys.exit(f'\nThe update is in a folder of its own ({update.name}): give it as the second folder.')
    print('\n' + ('This dump is ready to build.' if ok else 'This dump cannot be built yet: see PROBLEM above.'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
