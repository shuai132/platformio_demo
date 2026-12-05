#include "dock_frame.h"
#include "aquarium_scene.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <sys/ioctl.h>
#include <unistd.h>

static_assert(aquarium::kWidth == kDockWidth && aquarium::kHeight == kDockHeight, "Panel dimensions must match the renderer");

namespace {

const char* framebufferPath = "/dev/fb0";
int framebuffer = -1;
int displayConsole = -1;
volatile std::sig_atomic_t stopRequested = 0;

void requestStop(int) {
  stopRequested = 1;
}

void restoreConsole() {
  ioctl(displayConsole, KDSETMODE, KD_TEXT);
  close(displayConsole);
}

bool takeDisplayConsole() {
  displayConsole = open("/dev/tty0", O_RDWR | O_NOCTTY | O_CLOEXEC);
  if (displayConsole < 0 || ioctl(displayConsole, KDSETMODE, KD_GRAPHICS) < 0) {
    perror("Switch display console to graphics");
    if (displayConsole >= 0) {
      close(displayConsole);
    }
    return false;
  }
  atexit(restoreConsole);
  return true;
}

bool isColorField(const fb_bitfield& field, unsigned offset, unsigned length) {
  return field.offset == offset && field.length == length && !field.msb_right;
}

int showColorBars() {
  if (!dock_display_init()) {
    return EXIT_FAILURE;
  }
  DockFrame frame;
  const uint16_t colors[] = {0xF800, 0x07E0, 0x001F, TFT_WHITE};
  for (int i = 0; i < 4; ++i) {
    frame.fillRect(i * (kDockWidth / 4), 0, kDockWidth / 4, kDockHeight, colors[i]);
  }
  frame.present();
  return EXIT_SUCCESS;
}

}  // namespace

extern "C" bool dock_display_init() {
  framebuffer = open(framebufferPath, O_WRONLY | O_CLOEXEC);
  if (framebuffer < 0) {
    perror(framebufferPath);
    return false;
  }

  fb_var_screeninfo format{};
  fb_fix_screeninfo layout{};
  if (ioctl(framebuffer, FBIOGET_VSCREENINFO, &format) < 0 ||
      ioctl(framebuffer, FBIOGET_FSCREENINFO, &layout) < 0) {
    perror("Query framebuffer");
  } else if (format.xres == kDockWidth && format.yres == kDockHeight &&
             format.xoffset == 0 && format.yoffset == 0 &&
             layout.type == FB_TYPE_PACKED_PIXELS && layout.visual == FB_VISUAL_TRUECOLOR &&
             layout.line_length == kDockWidth * sizeof(uint16_t) &&
             layout.smem_len >= kDockWidth * kDockHeight * sizeof(uint16_t) &&
             format.bits_per_pixel == 16 && !format.grayscale &&
             isColorField(format.red, 11, 5) && isColorField(format.green, 5, 6) &&
             isColorField(format.blue, 0, 5)) {
    return true;
  } else {
    fprintf(stderr, "%s must provide a packed 280x240 RGB565 framebuffer\n", framebufferPath);
  }

  close(framebuffer);
  framebuffer = -1;
  return false;
}

extern "C" void dock_display_write(uint16_t* pixels, int width, int height) {
  const size_t size = size_t(width) * height * sizeof(*pixels);
  const auto* bytes = reinterpret_cast<const unsigned char*>(pixels);
  for (size_t offset = 0; offset < size;) {
    const ssize_t written = pwrite(framebuffer, bytes + offset, size - offset, offset);
    if (written < 0 && errno == EINTR) {
      continue;
    }
    if (written <= 0) {
      if (written == 0) {
        errno = EIO;
      }
      perror("Write framebuffer");
      exit(EXIT_FAILURE);
    }
    offset += written;
  }
}

extern "C" uint32_t dock_micros() {
  timespec now{};
  if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
    perror("Read monotonic clock");
    exit(EXIT_FAILURE);
  }
  return uint32_t(uint64_t(now.tv_sec) * 1000000 + now.tv_nsec / 1000);
}

extern "C" void dock_yield() {
  const timespec delay{0, 1000000};
  nanosleep(&delay, nullptr);
}

int main(int argc, char** argv) {
  constexpr uint32_t frameIntervalUs = 1000000 / aquarium::kFramesPerSecond;
  setvbuf(stdout, nullptr, _IOLBF, 0);
  if (argc == 2 && strcmp(argv[1], "--test-bars") == 0) {
    return showColorBars();
  }
  if (argc > 2 || (argc == 2 && argv[1][0] == '-')) {
    fprintf(stderr, "Usage: %s [--test-bars | /dev/fbN]\n", argv[0]);
    return EXIT_FAILURE;
  }
  if (argc == 2) {
    framebufferPath = argv[1];
  }
  if (!dock_display_init() || !takeDisplayConsole()) {
    return EXIT_FAILURE;
  }

  std::signal(SIGINT, requestStop);
  std::signal(SIGTERM, requestStop);
  puts("Aquarium ready (neon seabed)");
  static DockFrame frame;
  float animationTime = 0;
  uint32_t lastFrame = dock_micros() - frameIntervalUs;
  while (!stopRequested) {
    const uint32_t now = dock_micros();
    const uint32_t elapsed = now - lastFrame;
    if (elapsed >= frameIntervalUs) {
      lastFrame = now;
      const float seconds = fminf(elapsed / 1000000.0f, 0.1f);
      animationTime += seconds;
      aquarium::renderFrame(static_cast<uint16_t*>(frame.getPointer()), animationTime);
      frame.present();
    }
    dock_yield();
  }
  return EXIT_SUCCESS;
}
