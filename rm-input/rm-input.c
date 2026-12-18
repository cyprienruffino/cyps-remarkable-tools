// rm-input: simulates touches and pen strokes on the tablet, by writing input
// events to the touchscreen's and the digitizer's device nodes, which the
// kernel delivers like real ones. Coordinates are screen pixels.
//
//   rm-input tap X Y
//   rm-input swipe X1 Y1 X2 Y2 [milliseconds]
//   rm-input pen X1,Y1 X2,Y2 ... [/ X1,Y1 ...]   pen strokes through the points,
//                                    "/" lifting the pen between strokes
//   rm-input eraser X1,Y1 ...        the same with the pen's eraser end
//   rm-input key KEY ...             presses keys on the Type Folio, by their
//                                    Linux names (positions): a, enter, esc,
//                                    ctrl+c, shift+a, altgr+2...
//   rm-input type TEXT               types letters, digits, spaces and
//                                    newlines, in the folio's own language
//   rm-input record [touch|pen|key] [seconds]   prints the raw events
//
// The screen size comes from the tablet's model (Paper Pro or Paper Pro
// Move); RM_SCREEN_WIDTH and RM_SCREEN_HEIGHT override it.

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define BITS_PER_LONG (sizeof(long) * 8)
#define TEST_BIT(bits, bit) ((bits)[(bit) / BITS_PER_LONG] & (1UL << ((bit) % BITS_PER_LONG)))

struct device {
    int fd;
    struct input_absinfo x, y, pressure;
};

static int screenWidth = 954;
static int screenHeight = 1696;

static void sleepMs(int ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static void emit(int fd, int type, int code, int value)
{
    struct input_event event;
    memset(&event, 0, sizeof event);
    event.type = type;
    event.code = code;
    event.value = value;
    if (write(fd, &event, sizeof event) != sizeof event) {
        perror("write");
        exit(1);
    }
}

static void report(int fd)
{
    emit(fd, EV_SYN, SYN_REPORT, 0);
}

// The Type Folio, the keyboard xochitl reads
static int openKeyboard(void)
{
    DIR *dir = opendir("/dev/input");
    struct dirent *entry;
    while (dir && (entry = readdir(dir))) {
        if (strncmp(entry->d_name, "event", 5) != 0) {
            continue;
        }
        char path[300];
        snprintf(path, sizeof path, "/dev/input/%s", entry->d_name);
        const int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        char name[256] = "";
        ioctl(fd, EVIOCGNAME(sizeof name), name);
        if (strcmp(name, "rM_Keyboard") == 0) {
            closedir(dir);
            return fd;
        }
        close(fd);
    }
    if (dir) {
        closedir(dir);
    }
    return -1;
}

struct keyName {
    const char *name;
    int code;
};

static const struct keyName keyNames[] = {
    { "esc", KEY_ESC }, { "1", KEY_1 }, { "2", KEY_2 }, { "3", KEY_3 }, { "4", KEY_4 },
    { "5", KEY_5 }, { "6", KEY_6 }, { "7", KEY_7 }, { "8", KEY_8 }, { "9", KEY_9 },
    { "0", KEY_0 }, { "minus", KEY_MINUS }, { "equal", KEY_EQUAL },
    { "backspace", KEY_BACKSPACE }, { "tab", KEY_TAB }, { "q", KEY_Q }, { "w", KEY_W },
    { "e", KEY_E }, { "r", KEY_R }, { "t", KEY_T }, { "y", KEY_Y }, { "u", KEY_U },
    { "i", KEY_I }, { "o", KEY_O }, { "p", KEY_P }, { "leftbrace", KEY_LEFTBRACE },
    { "rightbrace", KEY_RIGHTBRACE }, { "enter", KEY_ENTER }, { "ctrl", KEY_LEFTCTRL },
    { "a", KEY_A }, { "s", KEY_S }, { "d", KEY_D }, { "f", KEY_F }, { "g", KEY_G },
    { "h", KEY_H }, { "j", KEY_J }, { "k", KEY_K }, { "l", KEY_L },
    { "semicolon", KEY_SEMICOLON }, { "apostrophe", KEY_APOSTROPHE }, { "grave", KEY_GRAVE },
    { "shift", KEY_LEFTSHIFT }, { "backslash", KEY_BACKSLASH }, { "z", KEY_Z }, { "x", KEY_X },
    { "c", KEY_C }, { "v", KEY_V }, { "b", KEY_B }, { "n", KEY_N }, { "m", KEY_M },
    { "comma", KEY_COMMA }, { "dot", KEY_DOT }, { "slash", KEY_SLASH },
    { "rightshift", KEY_RIGHTSHIFT }, { "alt", KEY_LEFTALT }, { "space", KEY_SPACE },
    { "capslock", KEY_CAPSLOCK }, { "102nd", KEY_102ND }, { "altgr", KEY_RIGHTALT },
    { "up", KEY_UP }, { "left", KEY_LEFT }, { "right", KEY_RIGHT }, { "down", KEY_DOWN },
    { "end", KEY_END }, { "home", KEY_HOME }, { "delete", KEY_DELETE },
    { "pageup", KEY_PAGEUP }, { "pagedown", KEY_PAGEDOWN }, { "meta", KEY_RIGHTMETA },
};

static int keyCode(const char *name, size_t length)
{
    for (size_t i = 0; i < sizeof keyNames / sizeof keyNames[0]; i++) {
        if (strlen(keyNames[i].name) == length && strncmp(keyNames[i].name, name, length) == 0) {
            return keyNames[i].code;
        }
    }
    return -1;
}

static void keyEvent(int fd, int code, int value)
{
    emit(fd, EV_KEY, code, value);
    report(fd);
}

// Presses the keys of a combination ("ctrl+c") together, then releases them
static int pressCombination(int fd, const char *combination)
{
    int codes[8];
    int count = 0;
    const char *start = combination;
    for (;;) {
        const char *plus = strchr(start, '+');
        const size_t length = plus ? (size_t)(plus - start) : strlen(start);
        const int code = keyCode(start, length);
        if (code < 0 || count == 8) {
            fprintf(stderr, "Unknown key: %.*s\n", (int)length, start);
            return 0;
        }
        codes[count++] = code;
        if (!plus) {
            break;
        }
        start = plus + 1;
    }
    for (int i = 0; i < count; i++) {
        keyEvent(fd, codes[i], 1);
        sleepMs(30);
    }
    for (int i = count - 1; i >= 0; i--) {
        keyEvent(fd, codes[i], 0);
        sleepMs(20);
    }
    sleepMs(30);
    return 1;
}

// The folio's language, as its driver reports it ("FR", "US"...)
static void keyboardLanguage(int fd, char *language, size_t size)
{
    char path[400];
    snprintf(language, size, "US");
    // /proc/self/fd/N points at /dev/input/eventN
    char link[300];
    snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
    const ssize_t length = readlink(path, link, sizeof link - 1);
    if (length <= 0) {
        return;
    }
    link[length] = 0;
    const char *name = strrchr(link, '/');
    snprintf(path, sizeof path, "/sys/class/input/%s/device/device/language", name ? name + 1 : link);
    FILE *file = fopen(path, "r");
    if (!file) {
        return;
    }
    if (fgets(language, (int)size, file)) {
        language[strcspn(language, "\n ")] = 0;
    }
    fclose(file);
}

// Types letters, digits, spaces and newlines, by the keys that give them in
// the folio's language: AZERTY moves a few letters, and its digits need Shift.
static int typeText(int fd, const char *text)
{
    char language[16];
    keyboardLanguage(fd, language, sizeof language);
    const int azerty = strcmp(language, "FR") == 0;
    for (const char *c = text; *c; c++) {
        char lower = *c;
        int shift = 0;
        if (*c >= 'A' && *c <= 'Z') {
            lower = (char)(*c - 'A' + 'a');
            shift = 1;
        }
        int code;
        if (lower >= 'a' && lower <= 'z') {
            char position = lower;
            if (azerty) {
                position = lower == 'a' ? 'q' : lower == 'q' ? 'a' : lower == 'z' ? 'w' : lower == 'w' ? 'z' : lower;
            }
            code = azerty && lower == 'm' ? KEY_SEMICOLON : keyCode(&position, 1);
        } else if (lower >= '0' && lower <= '9') {
            code = keyCode(&lower, 1);
            shift = azerty;
        } else if (lower == ' ') {
            code = KEY_SPACE;
        } else if (lower == '\n') {
            code = KEY_ENTER;
        } else {
            fprintf(stderr, "Can't type '%c' (layout %s): press its key with rm-input key\n", *c, language);
            return 0;
        }
        if (shift) {
            keyEvent(fd, KEY_LEFTSHIFT, 1);
        }
        sleepMs(20);
        keyEvent(fd, code, 1);
        sleepMs(30);
        keyEvent(fd, code, 0);
        sleepMs(20);
        if (shift) {
            keyEvent(fd, KEY_LEFTSHIFT, 0);
        }
        sleepMs(40);
    }
    return 1;
}

// The screen size of the tablet's model
static void detectScreen(void)
{
    FILE *file = fopen("/sys/devices/soc0/machine", "r");
    char machine[128] = "";
    if (file) {
        if (!fgets(machine, sizeof machine, file)) {
            machine[0] = 0;
        }
        fclose(file);
    }
    if (strstr(machine, "Ferrari")) {
        screenWidth = 1620;
        screenHeight = 2160;
    }
}

// Finds the first input device with the key and the absolute axis
static int openDevice(struct device *device, int key, int xAxis, int yAxis, int pressureAxis)
{
    DIR *dir = opendir("/dev/input");
    struct dirent *entry;
    while (dir && (entry = readdir(dir))) {
        if (strncmp(entry->d_name, "event", 5) != 0) {
            continue;
        }
        char path[300];
        snprintf(path, sizeof path, "/dev/input/%s", entry->d_name);
        const int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        unsigned long keys[KEY_MAX / BITS_PER_LONG + 1] = { 0 };
        unsigned long axes[ABS_MAX / BITS_PER_LONG + 1] = { 0 };
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof axes), axes);
        if (TEST_BIT(keys, key) && TEST_BIT(axes, xAxis) && TEST_BIT(axes, yAxis)) {
            device->fd = fd;
            ioctl(fd, EVIOCGABS(xAxis), &device->x);
            ioctl(fd, EVIOCGABS(yAxis), &device->y);
            memset(&device->pressure, 0, sizeof device->pressure);
            if (pressureAxis >= 0 && TEST_BIT(axes, pressureAxis)) {
                ioctl(fd, EVIOCGABS(pressureAxis), &device->pressure);
            }
            closedir(dir);
            return 1;
        }
        close(fd);
    }
    if (dir) {
        closedir(dir);
    }
    return 0;
}

static int scale(int value, int size, const struct input_absinfo *axis)
{
    return axis->minimum + (long)value * (axis->maximum - axis->minimum) / size;
}

// Mirrors what a real finger sends on the Paper Pro Move: a new tracking id,
// the position and the touch size, no slot or pressure, and the size dropping
// to 0 before the finger lifts
static void touchDown(struct device *touch, int x, int y)
{
    static int trackingId = 0;
    if (trackingId == 0) {
        trackingId = 1000 + (int)(time(NULL) % 30000);
    }
    emit(touch->fd, EV_ABS, ABS_MT_TRACKING_ID, trackingId++);
    emit(touch->fd, EV_ABS, ABS_MT_POSITION_X, scale(x, screenWidth, &touch->x));
    emit(touch->fd, EV_ABS, ABS_MT_POSITION_Y, scale(y, screenHeight, &touch->y));
    emit(touch->fd, EV_ABS, ABS_MT_TOUCH_MAJOR, 12);
    emit(touch->fd, EV_KEY, BTN_TOUCH, 1);
    report(touch->fd);
}

static void touchMove(struct device *touch, int x, int y)
{
    emit(touch->fd, EV_ABS, ABS_MT_POSITION_X, scale(x, screenWidth, &touch->x));
    emit(touch->fd, EV_ABS, ABS_MT_POSITION_Y, scale(y, screenHeight, &touch->y));
    report(touch->fd);
}

static void touchUp(struct device *touch)
{
    emit(touch->fd, EV_ABS, ABS_MT_TOUCH_MAJOR, 0);
    report(touch->fd);
    sleepMs(10);
    emit(touch->fd, EV_ABS, ABS_MT_TRACKING_ID, -1);
    emit(touch->fd, EV_KEY, BTN_TOUCH, 0);
    report(touch->fd);
}

static void penAt(struct device *pen, int x, int y, int pressure)
{
    emit(pen->fd, EV_ABS, ABS_X, scale(x, screenWidth, &pen->x));
    emit(pen->fd, EV_ABS, ABS_Y, scale(y, screenHeight, &pen->y));
    emit(pen->fd, EV_ABS, ABS_PRESSURE, pressure);
    report(pen->fd);
}

static void record(struct device *device, int seconds)
{
    const time_t end = time(NULL) + seconds;
    struct timeval start = { 0, 0 };
    while (time(NULL) < end) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(device->fd, &fds);
        struct timeval timeout = { 0, 200000 };
        if (select(device->fd + 1, &fds, NULL, NULL, &timeout) <= 0) {
            continue;
        }
        struct input_event event;
        if (read(device->fd, &event, sizeof event) != sizeof event) {
            break;
        }
        if (start.tv_sec == 0) {
            start = event.time;
        }
        const long ms = (event.time.tv_sec - start.tv_sec) * 1000 + (event.time.tv_usec - start.tv_usec) / 1000;
        printf("%6ld ms  type %d  code %3d  value %d\n", ms, event.type, event.code, event.value);
        fflush(stdout);
    }
}

static int usage(void)
{
    fprintf(stderr, "Usage: rm-input tap X Y\n"
                    "       rm-input swipe X1 Y1 X2 Y2 [milliseconds]\n"
                    "       rm-input pen X1,Y1 X2,Y2 ... [/ X1,Y1 ...]\n"
                    "       rm-input eraser X1,Y1 ...\n"
                    "       rm-input key KEY[+KEY...] ...\n"
                    "       rm-input type TEXT\n"
                    "       rm-input record [touch|pen|key] [seconds]\n");
    return 1;
}

int main(int argc, char *argv[])
{
    detectScreen();
    if (getenv("RM_SCREEN_WIDTH")) {
        screenWidth = atoi(getenv("RM_SCREEN_WIDTH"));
    }
    if (getenv("RM_SCREEN_HEIGHT")) {
        screenHeight = atoi(getenv("RM_SCREEN_HEIGHT"));
    }
    if (argc < 2) {
        return usage();
    }

    if (strcmp(argv[1], "tap") == 0 || strcmp(argv[1], "swipe") == 0) {
        const int swipe = strcmp(argv[1], "swipe") == 0;
        if ((!swipe && argc != 4) || (swipe && argc != 6 && argc != 7)) {
            return usage();
        }
        struct device touch;
        if (!openDevice(&touch, BTN_TOUCH, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_PRESSURE)) {
            fprintf(stderr, "No touchscreen found\n");
            return 1;
        }
        const int x1 = atoi(argv[2]), y1 = atoi(argv[3]);
        touchDown(&touch, x1, y1);
        if (swipe) {
            const int x2 = atoi(argv[4]), y2 = atoi(argv[5]);
            const int duration = argc == 7 ? atoi(argv[6]) : 300;
            const int steps = duration / 10 > 1 ? duration / 10 : 1;
            for (int i = 1; i <= steps; i++) {
                sleepMs(10);
                touchMove(&touch, x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps);
            }
        } else {
            sleepMs(80);
        }
        touchUp(&touch);
        return 0;
    }

    if (strcmp(argv[1], "key") == 0 || strcmp(argv[1], "type") == 0) {
        if (argc < 3) {
            return usage();
        }
        const int fd = openKeyboard();
        if (fd < 0) {
            fprintf(stderr, "No Type Folio: attach it first\n");
            return 1;
        }
        if (strcmp(argv[1], "type") == 0) {
            return typeText(fd, argv[2]) ? 0 : 1;
        }
        for (int i = 2; i < argc; i++) {
            if (!pressCombination(fd, argv[i])) {
                return 1;
            }
        }
        return 0;
    }

    if (strcmp(argv[1], "record") == 0 && argc > 2 && strcmp(argv[2], "key") == 0) {
        struct device keyboard = { .fd = openKeyboard() };
        if (keyboard.fd < 0) {
            fprintf(stderr, "No Type Folio: attach it first\n");
            return 1;
        }
        record(&keyboard, argc > 3 ? atoi(argv[3]) : 10);
        return 0;
    }

    if (strcmp(argv[1], "record") == 0) {
        const int pen = argc > 2 && strcmp(argv[2], "pen") == 0;
        struct device device;
        if (pen ? !openDevice(&device, BTN_TOOL_PEN, ABS_X, ABS_Y, ABS_PRESSURE)
                : !openDevice(&device, BTN_TOUCH, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_PRESSURE)) {
            fprintf(stderr, "Device not found\n");
            return 1;
        }
        record(&device, argc > 3 ? atoi(argv[3]) : 10);
        return 0;
    }

    if (strcmp(argv[1], "pen") == 0 || strcmp(argv[1], "eraser") == 0) {
        if (argc < 3) {
            return usage();
        }
        const int tool = strcmp(argv[1], "eraser") == 0 ? BTN_TOOL_RUBBER : BTN_TOOL_PEN;
        struct device pen;
        if (!openDevice(&pen, BTN_TOOL_PEN, ABS_X, ABS_Y, ABS_PRESSURE)) {
            fprintf(stderr, "No pen digitizer found\n");
            return 1;
        }
        const int pressure = pen.pressure.maximum ? pen.pressure.maximum / 2 : 1;
        int lastX = 0, lastY = 0;
        int down = 0;
        for (int i = 2; i <= argc; i++) {
            if (i == argc || strcmp(argv[i], "/") == 0) {
                if (down) {
                    // Lift, then leave proximity
                    emit(pen.fd, EV_KEY, BTN_TOUCH, 0);
                    penAt(&pen, lastX, lastY, 0);
                    sleepMs(30);
                    emit(pen.fd, EV_KEY, tool, 0);
                    report(pen.fd);
                    sleepMs(120);
                    down = 0;
                }
                continue;
            }
            int x, y;
            if (sscanf(argv[i], "%d,%d", &x, &y) != 2) {
                return usage();
            }
            if (!down) {
                // Hover in, then touch down
                emit(pen.fd, EV_KEY, tool, 1);
                penAt(&pen, x, y, 0);
                sleepMs(30);
                emit(pen.fd, EV_KEY, BTN_TOUCH, 1);
                penAt(&pen, x, y, pressure);
                down = 1;
            } else {
                // Interpolate, like a real pen reporting at a high rate
                for (int step = 1; step <= 10; step++) {
                    sleepMs(8);
                    penAt(&pen, lastX + (x - lastX) * step / 10, lastY + (y - lastY) * step / 10, pressure);
                }
            }
            lastX = x;
            lastY = y;
        }
        return 0;
    }

    return usage();
}
