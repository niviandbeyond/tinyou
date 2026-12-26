"""Passes the board code from AWS to the board over the USB cable.   python join.py PORT [SECONDS]
Copy BoardCode in the Outputs tab first. The code is taken from the clipboard, never shown or saved, and the clipboard is emptied after it worked. Needs pyserial."""
import re, sys, time, tkinter
import serial

CODE = re.compile(r'[a-z0-9.-]{8,63}\.[a-z0-9.-]{6,20}\.[a-z0-9-]{20}')         # the same shape as in Away::join


def clipboard(clear=False):
    t = tkinter.Tk()
    t.withdraw()
    try:
        if clear: t.clipboard_clear(); t.update(); return ''
        return t.clipboard_get().strip()
    except tkinter.TclError: return ''
    finally: t.destroy()


end = time.time() + float(sys.argv[2] if len(sys.argv) > 2 else 600)
board = serial.Serial()
board.port, board.baudrate, board.timeout, board.dtr, board.rts = sys.argv[1], 115200, .3, False, False          # without these two the board restarts
board.open()
print('Waiting for the code. In AWS, open Outputs and press the copy button beside BoardCode.', flush=True)
while not CODE.fullmatch(code := clipboard()):
    if time.time() > end: sys.exit('No board code on the clipboard.')
    board.read(4096)
    time.sleep(1)
print('The code is there. Passing it on...', flush=True)
board.write(b'\n!join ' + code.encode() + b'\n')
end = time.time() + 120
while time.time() < end:
    line = board.readline().decode(errors='replace').strip().replace(code, '(the code)')
    if line: print(line, flush=True)
    if line.startswith('[aws] connected'): clipboard(clear=True); print('Done: the board is connected to AWS.'); break
    if 'not a board code' in line or 'did not work' in line: sys.exit('The board could not join.')
else: sys.exit('No answer in two minutes.')
