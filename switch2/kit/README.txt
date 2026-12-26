GowIIINx2 BY Hope Goblin - PC kit

The full guide, with help, is the README at the top of this project: https://github.com/Hope-Goblin/GowIIINx2

YOU NEED
  God of War III Remastered for PS4, CUSA01623 (US) or CUSA01715 (Europe), with update 01.02, decrypted.
  Docker Desktop, open. GowIIINx2.nro in this folder: the PC kit of the release already has it.

IN SHORT
  1. Drag the game folder (the one with eboot.bin) onto 1-make-game-file.bat.
     With the update in a folder of another name, in a Command Prompt here:
         1-make-game-file.bat "C:\path\CUSA01623" "C:\path\update"
  2. Open OunceShell's FTP server on the console, put its address in console-ip.txt, and drag the game folder onto
     2-send-to-switch.bat. If it is cut, run it again: it goes on from there.
  3. Close OunceShell. Hold R while starting an installed game, pick GowIIINx2, open Shaders and press Y, once.
  4. Play.
  After a crash: open the FTP server again and run get-logs.bat.
  Linux and macOS: gowiiinx2.sh does the same.
  If the PC runs out of memory: type  set JOBS=1  before the .bat, in a Command Prompt.

NEVER start the Switch 1 gow3_switch.nro on a Switch 2: it can leave a black screen until you force the console off.
DO NOT SHARE the "out" folder: it is made from your copy of the game.
