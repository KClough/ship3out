// Headless melonDS driver: runs a ROM for N frames, presses keys on a schedule,
// writes PPM screenshots, prints debug output (no$gba message port) to stdout.
#include "NDS.h"
#include "NDSCart.h"
#include "Platform.h"
#include "GPU.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string_view>
#include <string>
#include <set>
#include <fstream>
using namespace melonDS;
namespace melonDS::Platform {
void SignalStop(StopReason, void*) {}
std::string GetLocalFilePath(const std::string& f) { return f; }
FileHandle* OpenFile(const std::string& path, FileMode mode) {
    const char* m = (mode & FileMode::Write) ? ((mode & FileMode::Read) ? "r+b" : "wb") : "rb";
    if ((mode & FileMode::Write) && !(mode & FileMode::NoCreate) && (mode & FileMode::Read)) { FILE* t=fopen(path.c_str(),"ab"); if(t) fclose(t); }
    return (FileHandle*)fopen(path.c_str(), m);
}
FileHandle* OpenLocalFile(const std::string& p, FileMode m) { return OpenFile(p, m); }
bool FileExists(const std::string& n) { FILE* f=fopen(n.c_str(),"rb"); if(f){fclose(f);return true;} return false; }
bool LocalFileExists(const std::string& n) { return FileExists(n); }
bool CheckFileWritable(const std::string&) { return true; }
bool CheckLocalFileWritable(const std::string&) { return true; }
bool CloseFile(FileHandle* f) { return fclose((FILE*)f)==0; }
bool IsEndOfFile(FileHandle* f) { return feof((FILE*)f); }
bool FileReadLine(char* s, int c, FileHandle* f) { return fgets(s,c,(FILE*)f)!=nullptr; }
u64 FilePosition(FileHandle* f) { return ftell((FILE*)f); }
bool FileSeek(FileHandle* f, s64 o, FileSeekOrigin w) { int ww = w==FileSeekOrigin::Start?SEEK_SET: w==FileSeekOrigin::Current?SEEK_CUR:SEEK_END; return fseek((FILE*)f,o,ww)==0; }
void FileRewind(FileHandle* f) { rewind((FILE*)f); }
u64 FileRead(void* d, u64 s, u64 c, FileHandle* f) { return fread(d,s,c,(FILE*)f); }
bool FileFlush(FileHandle* f) { return fflush((FILE*)f)==0; }
u64 FileWrite(const void* d, u64 s, u64 c, FileHandle* f) { return fwrite(d,s,c,(FILE*)f); }
u64 FileWriteFormatted(FileHandle* f, const char* fmt, ...) { va_list a; va_start(a,fmt); int r=vfprintf((FILE*)f,fmt,a); va_end(a); return r; }
u64 FileLength(FileHandle* f) { long p=ftell((FILE*)f); fseek((FILE*)f,0,SEEK_END); long l=ftell((FILE*)f); fseek((FILE*)f,p,SEEK_SET); return l; }
void Log(LogLevel level, const char* fmt, ...) {
    if (level == LogLevel::Debug && strcmp(fmt, "%c") != 0 && strcmp(fmt, "%s") != 0) return;
    va_list a; va_start(a,fmt); vfprintf(stdout,fmt,a); va_end(a); fflush(stdout);
}
struct Thread { std::thread t; };
Thread* Thread_Create(std::function<void()> f) { auto* t=new Thread; t->t=std::thread(f); return t; }
void Thread_Free(Thread* t) { if(t->t.joinable()) t->t.detach(); delete t; }
void Thread_Wait(Thread* t) { if(t->t.joinable()) t->t.join(); }
struct Semaphore { std::mutex m; std::condition_variable c; int n=0; };
Semaphore* Semaphore_Create() { return new Semaphore; }
void Semaphore_Free(Semaphore* s) { delete s; }
void Semaphore_Reset(Semaphore* s) { std::lock_guard<std::mutex> l(s->m); s->n=0; }
void Semaphore_Wait(Semaphore* s) { std::unique_lock<std::mutex> l(s->m); s->c.wait(l,[&]{return s->n>0;}); s->n--; }
bool Semaphore_TryWait(Semaphore* s, int ms) { std::unique_lock<std::mutex> l(s->m); if(!s->c.wait_for(l,std::chrono::milliseconds(ms),[&]{return s->n>0;})) return false; s->n--; return true; }
void Semaphore_Post(Semaphore* s, int c) { { std::lock_guard<std::mutex> l(s->m); s->n+=c; } s->c.notify_all(); }
struct Mutex { std::mutex m; };
Mutex* Mutex_Create() { return new Mutex; }
void Mutex_Free(Mutex* m) { delete m; }
void Mutex_Lock(Mutex* m) { m->m.lock(); }
void Mutex_Unlock(Mutex* m) { m->m.unlock(); }
bool Mutex_TryLock(Mutex* m) { return m->m.try_lock(); }
void Sleep(u64 us) { std::this_thread::sleep_for(std::chrono::microseconds(us)); }
u64 GetMSCount() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
u64 GetUSCount() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void WriteNDSSave(const u8*, u32, u32, u32, void*) {}
void WriteGBASave(const u8*, u32, u32, u32, void*) {}
void WriteFirmware(const Firmware&, u32, u32, void*) {}
void WriteDateTime(int, int, int, int, int, int, void*) {}
void MP_Begin(void*) {} void MP_End(void*) {}
int MP_SendPacket(u8*, int, u64, void*) { return 0; }
int MP_RecvPacket(u8*, u64*, void*) { return 0; }
int MP_SendCmd(u8*, int, u64, void*) { return 0; }
int MP_SendReply(u8*, int, u64, u16, void*) { return 0; }
int MP_SendAck(u8*, int, u64, void*) { return 0; }
int MP_RecvHostPacket(u8*, u64*, void*) { return 0; }
u16 MP_RecvReplies(u8*, u64, u16, void*) { return 0; }
int Net_SendPacket(u8*, int, void*) { return 0; }
int Net_RecvPacket(u8*, void*) { return 0; }
void Camera_Start(int, void*) {} void Camera_Stop(int, void*) {}
void Camera_CaptureFrame(int, u32*, int, int, bool, void*) {}
void Mic_Start(void*) {} void Mic_Stop(void*) {}
int Mic_ReadInput(s16*, int, void*) { return 0; }
AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder*) {}
bool AAC_Configure(AACDecoder*, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder*, const void*, int, void*, int) { return false; }
bool Addon_KeyDown(KeyType, void*) { return false; }
void Addon_RumbleStart(u32, void*) {} void Addon_RumbleStop(void*) {}
float Addon_MotionQuery(MotionQueryType, void*) { return 0; }
DynamicLibrary* DynamicLibrary_Load(const char*) { return nullptr; }
void DynamicLibrary_Unload(DynamicLibrary*) {}
void* DynamicLibrary_LoadFunction(DynamicLibrary*, const char*) { return nullptr; }
}
static bool shot(NDS& nds, const std::string& path) {
    void *top, *bot;
    if (!nds.GPU.GetFramebuffers(&top, &bot)) {
        fprintf(stderr, "No software framebuffers\n");
        return false;
    }
    std::ofstream file(path, std::ios::binary);
    file << "P6\n256 384\n255\n";
    for (const void* screen : {top, bot}) {
        auto pixels = static_cast<const u32*>(screen);
        for (int y = 0; y < 192; ++y) {
            char row[256 * 3];
            for (int x = 0; x < 256; ++x) {
                u32 c = *pixels++;
                row[x * 3] = char(c >> 16);
                row[x * 3 + 1] = char(c >> 8);
                row[x * 3 + 2] = char(c);
            }
            file.write(row, sizeof(row));
        }
    }
    file.close();
    if (!file) fprintf(stderr, "Cannot write screenshot: %s\n", path.c_str());
    return bool(file);
}

static int number(std::string_view text, int min, int max) {
    int value;
    const auto end = text.data() + text.size();
    auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || value < min || value > max) {
        fprintf(stderr, "Expected an integer in [%d, %d], got '%.*s'\n",
                min, max, int(text.size()), text.data());
        exit(1);
    }
    return value;
}

int main(int argc, char** argv) {
    if (argc < 4 || argc > 7) {
        fprintf(stderr, "usage: headless ROM FRAMES OUTDIR [PRESS_EVERY [SHOT_FRAMES [KEY_BIT]]]\n"
                        "SHOT_FRAMES: comma-separated frame numbers; KEY_BIT: A=0 B=1 (default) Start=3\n"
                        "MELONDS_DEBUG_RAM=1 enables the 8 MiB DS debugger unit.\n"
                        "MELONDS_SD=PATH attaches a writable homebrew SD image.\n"
                        "MELONDS_KEYS=PATH reads frame and held-button mask pairs in decimal.\n"
                        "MELONDS_JIT=1 enables the JIT in JIT-capable builds.\n");
        return 1;
    }
    const int frames = number(argv[2], 1, INT32_MAX - 1);
    const std::string out = argv[3];
    const int every = argc > 4 ? number(argv[4], 0, INT32_MAX) : 0;
    const int keybit = argc > 6 ? number(argv[6], 0, 11) : 1;
    std::set<int> shots;
    if (argc > 5 && *argv[5]) {
        std::string_view list = argv[5];
        for (;;) {
            auto comma = list.find(',');
            shots.insert(number(list.substr(0, comma), 1, frames));
            if (comma == list.npos) break;
            list.remove_prefix(comma + 1);
        }
    }
    std::ifstream in(argv[1], std::ios::binary | std::ios::ate);
    const std::streamoff length = in.tellg();
    if (length <= 0 || length > 512 * 1024 * 1024) {
        fprintf(stderr, "Missing, empty or oversized ROM: %s\n", argv[1]);
        return 1;
    }
    std::unique_ptr<u8[]> rom(new u8[length]);
    if (!in.seekg(0).read(reinterpret_cast<char*>(rom.get()), length)) {
        fprintf(stderr, "Cannot read ROM: %s\n", argv[1]);
        return 1;
    }
    NDSCart::NDSCartArgs cartArgs;
    if (const char *path = getenv("MELONDS_SD"); path && *path)
        cartArgs.SDCard = FATStorageArgs{path, 0, false, std::nullopt};
    auto cart = NDSCart::ParseROM(std::move(rom), u32(length), nullptr, std::move(cartArgs));
    if (!cart) { fprintf(stderr, "bad rom\n"); return 1; }
    std::error_code ec;
    std::filesystem::create_directories(out, ec);
    if (ec) {
        fprintf(stderr, "%s: %s\n", out.c_str(), ec.message().c_str());
        return 1;
    }
    const char *wav = getenv("WAV"), *profile = getenv("PROFILE");
    const int wav_from = getenv("WAV_FROM") ? number(getenv("WAV_FROM"), 0, INT32_MAX) : 0;
    const int prof_from = getenv("PROFILE_FROM") ? number(getenv("PROFILE_FROM"), 0, INT32_MAX) : 0;
    const u32 prof_word = getenv("PROFILE_WORD") ? (u32)strtoul(getenv("PROFILE_WORD"), nullptr, 16) : 0;
    std::ofstream audio;
    if (wav) {
        audio.open(wav, std::ios::binary);
        if (!audio.seekp(44)) { fprintf(stderr, "Cannot open WAV: %s\n", wav); return 1; }
    }
    std::unique_ptr<FILE, int(*)(FILE*)> prof(profile ? fopen(profile, "w") : nullptr, fclose);
    if (profile && !prof) { perror(profile); return 1; }
    NDSArgs args;
    const char *jit = getenv("MELONDS_JIT");
    if (!jit || strcmp(jit, "1")) args.JIT = std::nullopt;
#ifndef JIT_ENABLED
    if (args.JIT) { fprintf(stderr, "Rebuild headless with ENABLE_JIT=ON\n"); return 1; }
#endif
    constexpr u32 rate = 32768;
    if (wav) args.OutputSampleRate = rate;
    auto console = std::make_unique<NDS>(std::move(args));
    NDS& nds = *console;
    nds.Reset();
    nds.SetNDSCart(std::move(cart));
    if (nds.NeedsDirectBoot()) nds.SetupDirectBoot("game.nds");
    nds.Start();
    std::ifstream keys;
    int next = 0;
    unsigned held = 0;
    if (const char *path = getenv("MELONDS_KEYS")) {
        keys.open(path);
        if (!(keys >> next) || next < 1) { fprintf(stderr, "Bad key schedule: %s\\n", path); return 1; }
    }
    auto t0 = std::chrono::steady_clock::now();
    for (int f = 1; f <= frames; f++) {
        if (f == next) {
            if (!(keys >> held) || held > 0xFFF) { fprintf(stderr, "Bad mask at frame %d\\n", f); return 1; }
            keys >> std::ws;
            if (!keys.eof() && (!(keys >> next) || next <= f)) {
                fprintf(stderr, "Bad key schedule after frame %d\\n", f);
                return 1;
            }
        }
        u32 mask = 0xFFF ^ held;
        if (every > 0 && f > 60 && (f % every) < 4) mask &= ~(1u << keybit);
        nds.SetKeyMask(mask);
        nds.RunFrame();
        if (!nds.IsRunning()) {
            fprintf(stderr, "Emulation stopped at frame %d\n", f);
            return 1;
        }
        if (wav) {
            s16 buf[4096 * 2];
            int got;
            while ((got = nds.SPU.ReadOutput(buf, 4096)) > 0)
                if (f >= wav_from) audio.write(reinterpret_cast<const char*>(buf), got * 4);
        }
        if (prof && f >= prof_from) {
            if (prof_word) fprintf(prof.get(), "%08x %08x %u\n", nds.ARM9.R[15], nds.ARM9.R[14], nds.ARM9Read32(prof_word));
            else fprintf(prof.get(), "%08x %08x\n", nds.ARM9.R[15], nds.ARM9.R[14]);
        }
        if (shots.count(f) && !shot(nds, out + "/f" + std::to_string(f) + ".ppm")) return 1;
    }
    if (!shot(nds, out + "/last.ppm")) return 1;
    if (prof && (ferror(prof.get()) || fclose(prof.release()) != 0)) {
        fprintf(stderr, "Cannot write profile: %s\n", profile);
        return 1;
    }
    if (wav) {
        const std::streamoff end = audio.tellp();
        if (end < 44 || end - 8 > UINT32_MAX) {
            fprintf(stderr, "Failed or oversized WAV: %s\n", wav);
            return 1;
        }
        audio.seekp(0);
        auto put32 = [&](u32 v) { audio.write(reinterpret_cast<const char*>(&v), 4); };
        auto put16 = [&](u16 v) { audio.write(reinterpret_cast<const char*>(&v), 2); };
        audio.write("RIFF", 4); put32(end - 8); audio.write("WAVEfmt ", 8);
        put32(16); put16(1); put16(2); put32(rate); put32(rate * 4); put16(4); put16(16);
        audio.write("data", 4); put32(end - 44);
        audio.close();
        if (!audio) { fprintf(stderr, "Cannot write WAV: %s\n", wav); return 1; }
    }
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    if (const char* pk = getenv("PEEK")) {
        u32 a = (u32)strtoul(pk, nullptr, 0); u32 v = nds.ARM9Read32(a);
        char msg[200]; int k = 0; for (; k < 199; k++) { msg[k] = (char)nds.ARM9Read8(v + k); if (!msg[k]) break; } msg[k] = 0;
        fprintf(stderr, "[peek] *%08x = %08x -> \"%s\"\n", a, v, msg);
    }
    fprintf(stderr, "\n[headless] %d frames in %.1fs host time\n", frames, s);
    return 0;
}
