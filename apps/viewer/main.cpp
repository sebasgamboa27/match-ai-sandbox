// Viewer entry point: SDL2 window + OpenGL 3 (WebGL 2 under Emscripten) + Dear ImGui.
//   masim_viewer [--seed N]
//   masim_viewer --seed N --capture 150 --every 4 --out frames/   render 150 frames, 4 ticks apart, as PPM files, then quit
//   masim_viewer --seed N --start 300                              fast-forward 300 ticks first
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"
#include "viewer.h"

#ifdef __EMSCRIPTEN__
#include <SDL_opengles2.h>
#include <emscripten.h>
#else
#define GL_SILENCE_DEPRECATION
#include <SDL_opengl.h>
#endif

namespace {

struct App {
  SDL_Window* window = nullptr;
  masim::viewer::Viewer* viewer = nullptr;
  Uint64 last = 0;
  bool running = true;
  int capture = 0;   // frames still to capture
  int captured = 0;
  int every = 4;
  std::string out;
};

long long parseInt(const char* s) {
  char* end = nullptr;
  const long long v = std::strtoll(s, &end, 10);
  if (end == s || *end != '\0') {
    std::fprintf(stderr, "expected a number, got '%s'\n", s);
    std::exit(2);
  }
  return v;
}

void writePpm(const std::string& path, int w, int h, const std::vector<unsigned char>& rgba) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return;
  std::fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int y = h - 1; y >= 0; --y) {   // OpenGL rows are bottom-up
    for (int x = 0; x < w; ++x)
      std::fwrite(&rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4u], 1, 3, f);
  }
  std::fclose(f);
}

void frame(void* arg) {
  App& app = *static_cast<App*>(arg);
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    ImGui_ImplSDL2_ProcessEvent(&ev);
    if (ev.type == SDL_QUIT) app.running = false;
    if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE) app.running = false;
  }
#ifdef __EMSCRIPTEN__
  // follow the browser window size
  const int cw = EM_ASM_INT({ return window.innerWidth; });
  const int ch = EM_ASM_INT({ return window.innerHeight; });
  int ww = 0, wh = 0;
  SDL_GetWindowSize(app.window, &ww, &wh);
  if (cw != ww || ch != wh) SDL_SetWindowSize(app.window, cw, ch);
#endif
  const Uint64 now = SDL_GetPerformanceCounter();
  const double dt = static_cast<double>(now - app.last) / static_cast<double>(SDL_GetPerformanceFrequency());
  app.last = now;
  if (app.capture > 0)
    app.viewer->advance(app.every);   // fixed steps: frames don't depend on real time
  else
    app.viewer->update(dt > 0.1 ? 0.1 : dt);

  ImGui_ImplOpenGL3_NewFrame();
  ImGui_ImplSDL2_NewFrame();
  ImGui::NewFrame();
  app.viewer->draw();
  ImGui::Render();
  int w = 0, h = 0;
  SDL_GL_GetDrawableSize(app.window, &w, &h);
  glViewport(0, 0, w, h);
  glClearColor(0.07f, 0.03f, 0.09f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

  if (app.capture > 0) {
    std::vector<unsigned char> px(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    char name[32];
    std::snprintf(name, sizeof name, "/frame_%04d.ppm", app.captured++);
    writePpm(app.out + name, w, h, px);
    if (--app.capture == 0) app.running = false;
  }
  SDL_GL_SwapWindow(app.window);
#ifdef __EMSCRIPTEN__
  if (!app.running) emscripten_cancel_main_loop();
#endif
}

void style() {
  ImGuiStyle& s = ImGui::GetStyle();
  ImGui::StyleColorsDark();
  s.WindowRounding = 0.0f;
  s.FrameRounding = 5.0f;
  s.GrabRounding = 5.0f;
  ImVec4* c = s.Colors;
  c[ImGuiCol_WindowBg] = ImVec4(0.07f, 0.03f, 0.09f, 0.97f);
  c[ImGuiCol_Header] = ImVec4(0.31f, 0.07f, 0.25f, 1.0f);
  c[ImGuiCol_HeaderHovered] = ImVec4(0.55f, 0.13f, 0.37f, 1.0f);
  c[ImGuiCol_HeaderActive] = ImVec4(0.55f, 0.13f, 0.37f, 1.0f);
  c[ImGuiCol_Button] = ImVec4(0.31f, 0.07f, 0.25f, 1.0f);
  c[ImGuiCol_ButtonHovered] = ImVec4(0.55f, 0.13f, 0.37f, 1.0f);
  c[ImGuiCol_ButtonActive] = ImVec4(0.86f, 0.67f, 0.80f, 1.0f);
  c[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.06f, 0.17f, 1.0f);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.25f, 0.09f, 0.24f, 1.0f);
  c[ImGuiCol_SliderGrab] = ImVec4(0.86f, 0.67f, 0.80f, 1.0f);
  c[ImGuiCol_CheckMark] = ImVec4(0.86f, 0.67f, 0.80f, 1.0f);
  c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.03f);
}

}   // namespace

int run(int argc, char** argv) {
  std::uint64_t seed = 1;
  App app;
  int width = 1600, height = 900;
  int select = -1;
  int start = 0;
  bool control = false;
  for (int i = 1; i < argc; ++i) {
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (!std::strcmp(argv[i], "--seed"))
      seed = static_cast<std::uint64_t>(parseInt(next()));
    else if (!std::strcmp(argv[i], "--capture"))
      app.capture = static_cast<int>(parseInt(next()));
    else if (!std::strcmp(argv[i], "--every"))
      app.every = static_cast<int>(parseInt(next()));
    else if (!std::strcmp(argv[i], "--out"))
      app.out = next();
    else if (!std::strcmp(argv[i], "--size")) {
      width = static_cast<int>(parseInt(next()));
      height = static_cast<int>(parseInt(next()));
    } else if (!std::strcmp(argv[i], "--select"))
      select = static_cast<int>(parseInt(next()));
    else if (!std::strcmp(argv[i], "--start"))
      start = static_cast<int>(parseInt(next()));
    else if (!std::strcmp(argv[i], "--control"))
      control = true;
  }
  if (app.capture > 0 && app.out.empty()) app.out = ".";

  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
    std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
#ifdef __EMSCRIPTEN__
  const char* glsl = "#version 300 es";
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
  const char* glsl = "#version 150";
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  app.window = SDL_CreateWindow("match-ai-sandbox", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (!app.window) {
    std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
    return 1;
  }
  SDL_GLContext gl = SDL_GL_CreateContext(app.window);
  SDL_GL_MakeCurrent(app.window, gl);
  SDL_GL_SetSwapInterval(app.capture > 0 ? 0 : 1);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  style();
  ImGui_ImplSDL2_InitForOpenGL(app.window, gl);
  ImGui_ImplOpenGL3_Init(glsl);

  masim::viewer::Viewer viewer(seed);
  viewer.select(select);
  viewer.advance(start);
  viewer.layers().control = control;
  app.viewer = &viewer;
  app.last = SDL_GetPerformanceCounter();
#ifdef __EMSCRIPTEN__
  emscripten_set_main_loop_arg(frame, &app, 0, true);
#else
  while (app.running) frame(&app);
#endif

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL2_Shutdown();
  ImGui::DestroyContext();
  SDL_GL_DeleteContext(gl);
  SDL_DestroyWindow(app.window);
  SDL_Quit();
  return 0;
}

int main(int argc, char** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "masim_viewer: %s\n", e.what());
    return 1;
  }
}
