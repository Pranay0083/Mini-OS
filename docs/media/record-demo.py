"""Records docs/media/demo.gif from a real run of ./mini_os.

Drives the binary in a pseudo-terminal (pty), emulates the screen with pyte,
and renders one PNG per frame with Pillow. Every glyph comes from the bytes
the process writes to the pty; only the keystrokes are scripted.

Usage (macOS; uses the Menlo system font):
    python3 -m venv venv && venv/bin/pip install pyte pillow
    make && venv/bin/python docs/media/record-demo.py . /tmp/frames
    ffmpeg -framerate 12 -i /tmp/frames/f%05d.png \
      -vf "split[a][b];[a]palettegen=max_colors=64:stats_mode=diff[p];[b][p]paletteuse=dither=none:diff_mode=rectangle" \
      -loop 0 docs/media/demo.gif
"""
import os, pty, select, sys, time, fcntl, termios, struct
import pyte
from PIL import Image, ImageDraw, ImageFont

COLS, ROWS = 84, 25
FPS = 12
BIN_DIR = sys.argv[1]
OUT = sys.argv[2]
os.makedirs(OUT, exist_ok=True)  # use an empty directory

# (pause_before_seconds, text_to_type). "\r" = Enter.
SCRIPT = [
    (0.6, "./mini_os\r"),
    (1.0, "write notes.txt hello from mini-os\r"),
    (0.7, "touch todo.txt\r"),
    (0.6, "ls\r"),
    (0.9, "read notes.txt\r"),
    (0.8, "starttask\r"),
    (0.6, "starttask\r"),
    (0.8, "calc 6 * 7\r"),
    (0.9, "memmap\r"),
    (1.8, "tasks\r"),
    (1.0, "kill 1\r"),
    (0.6, "tasks\r"),
    (1.0, "exit\r"),
]
TYPE_DELAY = 0.045
TAIL = 1.4

env = dict(os.environ, PS1="$ ", TERM="xterm-256color",
           BASH_SILENCE_DEPRECATION_WARNING="1")
pid, fd = pty.fork()
if pid == 0:
    os.chdir(BIN_DIR)
    os.execvpe("/bin/bash", ["/bin/bash", "--norc", "--noprofile", "-i"], env)
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))

screen = pyte.Screen(COLS, ROWS)
stream = pyte.ByteStream(screen)

# Build the keystroke timeline.
events, t = [], 0.0
for pause, text in SCRIPT:
    t += pause
    for ch in text:
        events.append((t, ch.encode()))
        t += TYPE_DELAY if ch != "\r" else 0.0
end_time = t + TAIL

# ---------- rendering ----------
FONT = "/System/Library/Fonts/Menlo.ttc"
SIZE = 17
font = ImageFont.truetype(FONT, SIZE, index=0)
bold = ImageFont.truetype(FONT, SIZE, index=1)
cw = round(font.getlength("M"))
ch_ = round(SIZE * 1.35)
PAD, BAR = 18, 30
W = COLS * cw + 2 * PAD
H = ROWS * ch_ + 2 * PAD + BAR
BG, FG = (13, 17, 23), (201, 209, 217)
PALETTE = {"black": (72, 79, 88), "red": (255, 123, 114), "green": (63, 185, 80),
           "yellow": (210, 153, 34), "blue": (88, 166, 255), "magenta": (188, 140, 255),
           "cyan": (57, 197, 207), "white": (230, 237, 243)}

def render(path):
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, W, BAR], fill=(22, 27, 34))
    for i, c in enumerate([(255, 95, 86), (255, 189, 46), (39, 201, 63)]):
        x = 16 + i * 20
        d.ellipse([x, 9, x + 12, 21], fill=c)
    title = "mini_os"
    d.text(((W - font.getlength(title)) / 2, 6), title, font=font, fill=(139, 148, 158))
    for y in range(ROWS):
        row = screen.buffer[y]
        for x in range(COLS):
            cell = row[x]
            if cell.data == " " or cell.data == "":
                continue
            col = PALETTE.get(cell.fg, FG) if cell.fg != "default" else FG
            d.text((PAD + x * cw, BAR + PAD + y * ch_), cell.data,
                   font=bold if cell.bold else font, fill=col)
    if not screen.cursor.hidden:
        cx, cy = PAD + screen.cursor.x * cw, BAR + PAD + screen.cursor.y * ch_
        d.rectangle([cx, cy + 2, cx + cw - 1, cy + ch_ - 2], fill=(201, 209, 217))
        c = screen.buffer[screen.cursor.y][screen.cursor.x].data
        if c.strip():
            d.text((cx, cy), c, font=font, fill=BG)
    img.save(path)

start = time.monotonic()
frame, next_frame, ei = 0, 0.0, 0
alive = True
while True:
    now = time.monotonic() - start
    while ei < len(events) and events[ei][0] <= now:
        os.write(fd, events[ei][1]); ei += 1
    r, _, _ = select.select([fd], [], [], 0.005)
    if r:
        try:
            data = os.read(fd, 65536)
            stream.feed(data)
        except OSError:
            alive = False
    if now >= next_frame:
        render(f"{OUT}/f{frame:05d}.png"); frame += 1
        next_frame += 1.0 / FPS
    if now >= end_time:
        break

try:
    os.kill(pid, 9)
except ProcessLookupError:
    pass
for _ in range(200):
    if os.waitpid(pid, os.WNOHANG)[0]:
        break
    time.sleep(0.01)
os.close(fd)
print("frames", frame, "size", W, H)
