#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <vector>
#include <algorithm>

#define FIXED_SHIFT 16
#define FIXED_ONE (1 << FIXED_SHIFT)
#define FLOAT_TO_FIXED(f) ((int32_t)((f) * FIXED_ONE))
#define FIXED_TO_FLOAT(x) ((float)(x) / FIXED_ONE)

typedef int32_t fixed_t;

inline fixed_t fixed_mul(fixed_t a, fixed_t b) {
    return (fixed_t)(((int64_t)a * b) >> FIXED_SHIFT);
}

inline fixed_t fixed_div(fixed_t a, fixed_t b) {
    return (fixed_t)(((int64_t)a << FIXED_SHIFT) / b);
}

#define TRIG_TABLE_SIZE 1024
static float sin_table[TRIG_TABLE_SIZE];
static float cos_table[TRIG_TABLE_SIZE];

void init_trig_tables() {
    for (int i = 0; i < TRIG_TABLE_SIZE; i++) {
        float angle = (i * 2.0f * 3.14159265f) / TRIG_TABLE_SIZE;
        sin_table[i] = sinf(angle);
        cos_table[i] = cosf(angle);
    }
}

inline float fast_sin(float angle) {
    int idx = (int)(angle * TRIG_TABLE_SIZE / (2.0f * 3.14159265f)) & (TRIG_TABLE_SIZE - 1);
    return sin_table[idx];
}

inline float fast_cos(float angle) {
    int idx = (int)(angle * TRIG_TABLE_SIZE / (2.0f * 3.14159265f)) & (TRIG_TABLE_SIZE - 1);
    return cos_table[idx];
}

class PerlinNoise {
private:
    static const int PERM_SIZE = 256;
    uint8_t perm[PERM_SIZE * 2];
    float grad[PERM_SIZE][2];
    
    float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }
    float lerp(float a, float b, float t) { return a + t * (b - a); }
    
    float dot_grad(int hash, float x, float y) {
        int h = hash & 7;
        float u = h < 4 ? x : y;
        float v = h < 4 ? y : x;
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    }
    
public:
    PerlinNoise() {
        for (int i = 0; i < PERM_SIZE; i++) {
            perm[i] = i;
            float angle = (i * 2.0f * 3.14159265f) / PERM_SIZE;
            grad[i][0] = fast_cos(angle);
            grad[i][1] = fast_sin(angle);
        }
        for (int i = PERM_SIZE - 1; i > 0; i--) {
            int j = rand() % (i + 1);
            std::swap(perm[i], perm[j]);
        }
        memcpy(perm + PERM_SIZE, perm, PERM_SIZE);
    }
    
    float noise(float x, float y) {
        int X = (int)floorf(x) & 255;
        int Y = (int)floorf(y) & 255;
        x -= floorf(x);
        y -= floorf(y);
        float u = fade(x);
        float v = fade(y);
        int A = perm[X] + Y;
        int B = perm[X + 1] + Y;
        return lerp(lerp(dot_grad(perm[A], x, y),
                         dot_grad(perm[B], x - 1, y), u),
                    lerp(dot_grad(perm[A + 1], x, y - 1),
                         dot_grad(perm[B + 1], x - 1, y - 1), u), v);
    }
};

struct Texture {
    int width, height;
    uint32_t* pixels;
    
    Texture(int w, int h) : width(w), height(h) {
        pixels = new uint32_t[w * h];
    }
    ~Texture() { delete[] pixels; }
    
    void generate_checkerboard(int size, uint32_t c1, uint32_t c2) {
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                pixels[y * width + x] = ((x / size + y / size) & 1) ? c2 : c1;
            }
        }
    }
    
    void generate_noise_texture(PerlinNoise& noise, float scale) {
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                float n = noise.noise(x * scale, y * scale);
                uint8_t v = (uint8_t)((n + 1) * 127.5f);
                pixels[y * width + x] = (v << 16) | (v << 8) | v;
            }
        }
    }
    
    void generate_circle_pattern(int rings, uint32_t c1, uint32_t c2) {
        int cx = width / 2, cy = height / 2;
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int dx = x - cx, dy = y - cy;
                int dist = (int)sqrtf(dx*dx + dy*dy);
                pixels[y * width + x] = ((dist / rings) & 1) ? c2 : c1;
            }
        }
    }
};

struct Weapon {
    char name[32];
    float damage;
    float fire_rate;
    float spread;
    float projectile_speed;
    int ammo;
    int max_ammo;
    float reload_time;
    uint32_t color;
    
    static Weapon generate_rifle() {
        Weapon w;
        strcpy(w.name, "Pulse Rifle");
        w.damage = 25.0f;
        w.fire_rate = 0.1f;
        w.spread = 0.05f;
        w.projectile_speed = 800.0f;
        w.ammo = w.max_ammo = 30;
        w.reload_time = 1.5f;
        w.color = 0xFF44AAFF;
        return w;
    }
    
    static Weapon generate_shotgun() {
        Weapon w;
        strcpy(w.name, "Scattergun");
        w.damage = 15.0f;
        w.fire_rate = 0.8f;
        w.spread = 0.3f;
        w.projectile_speed = 600.0f;
        w.ammo = w.max_ammo = 8;
        w.reload_time = 2.0f;
        w.color = 0xFFFF8844;
        return w;
    }
    
    static Weapon generate_random() {
        Weapon w;
        sprintf(w.name, "WPN-%04X", rand() & 0xFFFF);
        w.damage = 10.0f + (rand() % 40);
        w.fire_rate = 0.05f + (rand() % 100) / 100.0f;
        w.spread = (rand() % 30) / 100.0f;
        w.projectile_speed = 400.0f + (rand() % 600);
        w.ammo = w.max_ammo = 10 + (rand() % 40);
        w.reload_time = 1.0f + (rand() % 200) / 100.0f;
        w.color = 0xFF000000 | (rand() % 0xFFFFFF);
        return w;
    }
};

struct Projectile {
    float x, y;
    float vx, vy;
    float damage;
    bool active;
    uint32_t color;
    float life;
    float max_life;
    
    void update(float dt) {
        x += vx * dt;
        y += vy * dt;
        life -= dt;
        if (life <= 0) active = false;
    }
};

class ProjectilePool {
private:
    static const int MAX_PROJECTILES = 256;
    Projectile projectiles[MAX_PROJECTILES];
    
public:
    ProjectilePool() {
        for (int i = 0; i < MAX_PROJECTILES; i++) {
            projectiles[i].active = false;
        }
    }
    
    Projectile* spawn(float x, float y, float angle, const Weapon& weapon) {
        for (int i = 0; i < MAX_PROJECTILES; i++) {
            if (!projectiles[i].active) {
                Projectile& p = projectiles[i];
                p.x = x;
                p.y = y;
                p.vx = fast_cos(angle) * weapon.projectile_speed;
                p.vy = fast_sin(angle) * weapon.projectile_speed;
                p.damage = weapon.damage;
                p.active = true;
                p.color = weapon.color;
                p.life = p.max_life = 3.0f;
                return &p;
            }
        }
        return nullptr;
    }
    
    void update_all(float dt) {
        for (int i = 0; i < MAX_PROJECTILES; i++) {
            if (projectiles[i].active) {
                projectiles[i].update(dt);
            }
        }
    }
    
    Projectile* get_active(int& count) {
        count = 0;
        for (int i = 0; i < MAX_PROJECTILES; i++) {
            if (projectiles[i].active) count++;
        }
        return projectiles;
    }
};

struct Enemy {
    float x, y;
    float health;
    float max_health;
    float speed;
    float damage;
    int behavior;
    float state_timer;
    uint32_t color;
    bool active;
    float size;
    
    void update(float dt, float player_x, float player_y) {
        float dx = player_x - x;
        float dy = player_y - y;
        float dist = sqrtf(dx*dx + dy*dy);
        
        state_timer -= dt;
        if (state_timer <= 0) {
            behavior = rand() % 3;
            state_timer = 2.0f + (rand() % 300) / 100.0f;
        }
        
        if (dist > 0.1f) {
            dx /= dist;
            dy /= dist;
            
            switch (behavior) {
                case 0:
                    x += dx * speed * dt;
                    y += dy * speed * dt;
                    break;
                case 1:
                    x += -dy * speed * dt;
                    y += dx * speed * dt;
                    break;
                case 2:
                    if (dist < 150) {
                        x -= dx * speed * dt;
                        y -= dy * speed * dt;
                    }
                    break;
            }
        }
    }
    
    static Enemy generate_random(float spawn_x, float spawn_y) {
        Enemy e;
        e.x = spawn_x;
        e.y = spawn_y;
        e.max_health = 50.0f + (rand() % 100);
        e.health = e.max_health;
        e.speed = 50.0f + (rand() % 100);
        e.damage = 10.0f + (rand() % 20);
        e.behavior = rand() % 3;
        e.state_timer = 2.0f;
        e.color = 0xFF000000 | (0xFF << 16) | (rand() % 0xFF);
        e.active = true;
        e.size = 16.0f + (rand() % 16);
        return e;
    }
};

struct Wall {
    float x1, y1, x2, y2;
    uint32_t color;
};

class Level {
private:
    static const int MAX_WALLS = 512;
    Wall walls[MAX_WALLS];
    int wall_count;
    PerlinNoise noise;
    
    void add_wall(float x1, float y1, float x2, float y2) {
        if (wall_count < MAX_WALLS) {
            walls[wall_count].x1 = x1;
            walls[wall_count].y1 = y1;
            walls[wall_count].x2 = x2;
            walls[wall_count].y2 = y2;
            walls[wall_count].color = 0xFF888888;
            wall_count++;
        }
    }
    
public:
    Level() : wall_count(0) {}
    
    void generate(int seed) {
        srand(seed);
        wall_count = 0;
        
        add_wall(0, 0, 1600, 0);
        add_wall(1600, 0, 1600, 1200);
        add_wall(1600, 1200, 0, 1200);
        add_wall(0, 1200, 0, 0);
        
        int num_rooms = 5 + (rand() % 10);
        struct Room { float x, y, w, h; };
        Room rooms[20];
        
        for (int i = 0; i < num_rooms; i++) {
            rooms[i].x = 100 + (rand() % 1400);
            rooms[i].y = 100 + (rand() % 1000);
            rooms[i].w = 100 + (rand() % 200);
            rooms[i].h = 80 + (rand() % 150);
            
            add_wall(rooms[i].x, rooms[i].y, rooms[i].x + rooms[i].w, rooms[i].y);
            add_wall(rooms[i].x + rooms[i].w, rooms[i].y, rooms[i].x + rooms[i].w, rooms[i].y + rooms[i].h);
            add_wall(rooms[i].x + rooms[i].w, rooms[i].y + rooms[i].h, rooms[i].x, rooms[i].y + rooms[i].h);
            add_wall(rooms[i].x, rooms[i].y + rooms[i].h, rooms[i].x, rooms[i].y);
        }
        
        for (int i = 0; i < num_rooms - 1; i++) {
            float cx1 = rooms[i].x + rooms[i].w / 2;
            float cy1 = rooms[i].y + rooms[i].h / 2;
            float cx2 = rooms[i+1].x + rooms[i+1].w / 2;
            float cy2 = rooms[i+1].y + rooms[i+1].h / 2;
            
            if (rand() & 1) {
                add_wall(cx1 - 40, cy1, cx2 + 40, cy1);
                add_wall(cx1 - 40, cy1 + 40, cx2 + 40, cy1 + 40);
                add_wall(cx2, cy1, cx2, cy2);
                add_wall(cx2 + 40, cy1, cx2 + 40, cy2);
            } else {
                add_wall(cx1, cy1 - 40, cx1, cy2 + 40);
                add_wall(cx1 + 40, cy1 - 40, cx1 + 40, cy2 + 40);
                add_wall(cx1, cy2, cx2, cy2);
                add_wall(cx1, cy2 + 40, cx2, cy2 + 40);
            }
        }
    }
    
    Wall* get_walls(int& count) const {
        count = wall_count;
        return const_cast<Wall*>(walls);
    }
};

class SoftwareRenderer {
private:
    HWND hwnd;
    HDC hdc;
    HDC memDC;
    HBITMAP hBitmap;
    BITMAPINFO bmi;
    uint32_t* pixels;
    int width, height;
    Texture* wall_texture;
    Texture* floor_texture;
    PerlinNoise noise;
    bool needsRedraw;
    
    inline uint32_t RGB888_to_BGR888(uint32_t c) {
        return ((c & 0xFF0000) >> 16) | (c & 0x00FF00) | ((c & 0x0000FF) << 16);
    }
    
    void draw_pixel(int x, int y, uint32_t color) {
        if (x >= 0 && x < width && y >= 0 && y < height) {
            pixels[y * width + x] = RGB888_to_BGR888(color);
        }
    }
    
    void draw_line_bresenham(int x0, int y0, int x1, int y1, uint32_t color) {
        int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy, e2;
        
        while (true) {
            draw_pixel(x0, y0, color);
            if (x0 == x1 && y0 == y1) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
    
    void draw_circle_filled(int cx, int cy, int r, uint32_t color) {
        for (int y = -r; y <= r; y++) {
            for (int x = -r; x <= r; x++) {
                if (x*x + y*y <= r*r) {
                    draw_pixel(cx + x, cy + y, color);
                }
            }
        }
    }
    
    void draw_rect_filled(int x, int y, int w, int h, uint32_t color) {
        for (int py = y; py < y + h; py++) {
            for (int px = x; px < x + w; px++) {
                draw_pixel(px, py, color);
            }
        }
    }
    
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    
public:
    SoftwareRenderer(int w, int h) : width(w), height(h), needsRedraw(true) {
        WNDCLASS wc = {0};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = "ProceduralShooter";
        RegisterClass(&wc);
        
        hwnd = CreateWindow("ProceduralShooter", "Procedural Shooter",
                            WS_POPUP | WS_VISIBLE,
                            100, 100, w, h, NULL, NULL, wc.hInstance, NULL);
        hwnd = CreateWindow("ProceduralShooter", "Procedural Shooter",
                            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                            CW_USEDEFAULT, CW_USEDEFAULT, w + 16, h + 39,
                            NULL, NULL, GetModuleHandle(NULL), NULL);
        hdc = GetDC(hwnd);
        
        memDC = CreateCompatibleDC(hdc);
        hBitmap = CreateCompatibleBitmap(hdc, width, height);
        SelectObject(memDC, hBitmap);
        
        pixels = new uint32_t[width * height];
        
        memset(&bmi, 0, sizeof(BITMAPINFO));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        
        wall_texture = new Texture(64, 64);
        wall_texture->generate_checkerboard(8, 0xFF666666, 0xFF444444);
        
        floor_texture = new Texture(128, 128);
        floor_texture->generate_noise_texture(noise, 0.1f);
        
        SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
        SetWindowLong(hwnd, GWL_EXSTYLE, GetWindowLong(hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    }
    
    ~SoftwareRenderer() {
        delete wall_texture;
        delete floor_texture;
        delete[] pixels;
        DeleteObject(hBitmap);
        DeleteDC(memDC);
        ReleaseDC(hwnd, hdc);
        DestroyWindow(hwnd);
    }
    
    void clear(uint32_t color) {
        uint32_t c = RGB888_to_BGR888(color);
        for (int i = 0; i < width * height; i++) {
            pixels[i] = c;
        }
    }
    
    void draw_world(const Level& level, float cam_x, float cam_y) {
        int wall_count;
        Wall* walls = level.get_walls(wall_count);
        
        for (int i = 0; i < wall_count; i++) {
            int x1 = (int)(walls[i].x1 - cam_x + width/2);
            int y1 = (int)(walls[i].y1 - cam_y + height/2);
            int x2 = (int)(walls[i].x2 - cam_x + width/2);
            int y2 = (int)(walls[i].y2 - cam_y + height/2);
            draw_line_bresenham(x1, y1, x2, y2, walls[i].color);
        }
    }
    
    void draw_enemy(const Enemy& e, float cam_x, float cam_y) {
        int x = (int)(e.x - cam_x + width/2);
        int y = (int)(e.y - cam_y + height/2);
        int r = (int)e.size;
        
        draw_circle_filled(x, y, r, e.color);
        
        float health_percent = e.health / e.max_health;
        int bar_width = (int)(r * 2 * health_percent);
        draw_rect_filled(x - r, y - r - 8, bar_width, 4, 0xFF00FF00);
        draw_rect_filled(x - r + bar_width, y - r - 8, r*2 - bar_width, 4, 0xFFFF0000);
    }
    
    void draw_projectile(const Projectile& p, float cam_x, float cam_y) {
        int x = (int)(p.x - cam_x + width/2);
        int y = (int)(p.y - cam_y + height/2);
        draw_circle_filled(x, y, 4, p.color);
    }
    
    void draw_player(float x, float y, float angle, float cam_x, float cam_y) {
        int px = (int)(x - cam_x + width/2);
        int py = (int)(y - cam_y + height/2);
        
        draw_circle_filled(px, py, 12, 0xFF00AAFF);
        
        int ax = px + (int)(fast_cos(angle) * 20);
        int ay = py + (int)(fast_sin(angle) * 20);
        draw_line_bresenham(px, py, ax, ay, 0xFFFF0000);
    }
    
    void draw_hud(int health, int ammo, int max_ammo, const Weapon& weapon) {
        draw_rect_filled(10, height - 30, health * 2, 20, 0xFF00AA00);
        draw_rect_filled(10, height - 30, 200, 20, 0xFF333333);
        draw_rect_filled(10, height - 30, health * 2, 20, 0xFF00FF00);
        
        draw_rect_filled(width - 210, height - 30, 200, 20, 0xFF333333);
        draw_rect_filled(width - 210, height - 30, (ammo * 200) / max_ammo, 20, weapon.color);
    }
    
    void present() {
        SetDIBits(memDC, hBitmap, 0, height, pixels, &bmi, DIB_RGB_COLORS);
        BitBlt(hdc, 0, 0, width, height, memDC, 0, 0, SRCCOPY);
    }
    
    HWND getHWND() { return hwnd; }
};

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    const int SCREEN_WIDTH = 800;
    const int SCREEN_HEIGHT = 600;
    
    init_trig_tables();
    
    SoftwareRenderer* renderer = new SoftwareRenderer(SCREEN_WIDTH, SCREEN_HEIGHT);
    Level level;
    ProjectilePool projectiles;
    
    level.generate(time(nullptr));
    
    float player_x = 800, player_y = 600;
    float player_angle = 0;
    float player_health = 100;
    float player_speed = 200;
    
    Weapon current_weapon = Weapon::generate_rifle();
    std::vector<Weapon> inventory;
    inventory.push_back(current_weapon);
    inventory.push_back(Weapon::generate_shotgun());
    inventory.push_back(Weapon::generate_random());
    int current_weapon_idx = 0;
    
    float fire_cooldown = 0;
    float reload_timer = 0;
    bool reloading = false;
    
    static const int MAX_ENEMIES = 64;
    Enemy enemies[MAX_ENEMIES];
    int enemy_count = 0;
    
    for (int i = 0; i < 10; i++) {
        if (enemy_count < MAX_ENEMIES) {
            enemies[enemy_count++] = Enemy::generate_random(
                400 + (rand() % 800),
                300 + (rand() % 600)
            );
        }
    }
    
    float spawn_timer = 0;
    
    bool running = true;
    MSG msg;
    DWORD last_time = GetTickCount();
    bool mouseDown = false;
    POINT mousePos;
    
    ShowCursor(FALSE);
    
    while (running) {
        DWORD current_time = GetTickCount();
        float dt = (current_time - last_time) / 1000.0f;
        last_time = current_time;
        
        if (dt > 0.1f) dt = 0.016f;
        
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
            }
            if (msg.message == WM_KEYDOWN) {
                if (msg.wParam == VK_SPACE) {
                    if (!reloading && current_weapon.ammo == 0) {
                        reloading = true;
                        reload_timer = current_weapon.reload_time;
                    }
                }
                if (msg.wParam == 'R') {
                    reloading = true;
                    reload_timer = current_weapon.reload_time;
                }
                if (msg.wParam >= '1' && msg.wParam <= '3') {
                    int idx = msg.wParam - '1';
                    if (idx < (int)inventory.size()) {
                        current_weapon_idx = idx;
                        current_weapon = inventory[idx];
                        reloading = false;
                        reload_timer = 0;
                    }
                }
                if (msg.wParam == VK_ESCAPE) {
                    running = false;
                }
            }
            if (msg.message == WM_LBUTTONDOWN) {
                mouseDown = true;
            }
            if (msg.message == WM_LBUTTONUP) {
                mouseDown = false;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        
        GetCursorPos(&mousePos);
        ScreenToClient(renderer->getHWND(), &mousePos);
        player_angle = atan2f((float)mousePos.y - SCREEN_HEIGHT/2, (float)mousePos.x - SCREEN_WIDTH/2);
        
        if (mouseDown && !reloading) {
            if (fire_cooldown <= 0 && current_weapon.ammo > 0) {
                for (int i = 0; i < 3; i++) {
                    float spread = (i - 1) * current_weapon.spread;
                    projectiles.spawn(player_x, player_y,
                                    player_angle + spread, current_weapon);
                }
                current_weapon.ammo--;
                fire_cooldown = current_weapon.fire_rate;
            }
        }
        
        float move_x = 0, move_y = 0;
        if (GetAsyncKeyState('W') & 0x8000) { move_y -= 1; }
        if (GetAsyncKeyState('S') & 0x8000) { move_y += 1; }
        if (GetAsyncKeyState('A') & 0x8000) { move_x -= 1; }
        if (GetAsyncKeyState('D') & 0x8000) { move_x += 1; }
        
        if (move_x != 0 || move_y != 0) {
            float len = sqrtf(move_x*move_x + move_y*move_y);
            move_x /= len;
            move_y /= len;
            player_x += move_x * player_speed * dt;
            player_y += move_y * player_speed * dt;
        }
        
        if (fire_cooldown > 0) fire_cooldown -= dt;
        if (reloading) {
            reload_timer -= dt;
            if (reload_timer <= 0) {
                current_weapon.ammo = current_weapon.max_ammo;
                reloading = false;
            }
        }
        
        projectiles.update_all(dt);
        
        for (int i = 0; i < enemy_count; i++) {
            if (enemies[i].active) {
                enemies[i].update(dt, player_x, player_y);
                
                float dx = enemies[i].x - player_x;
                float dy = enemies[i].y - player_y;
                float dist = sqrtf(dx*dx + dy*dy);
                if (dist < 28) {
                    player_health -= enemies[i].damage * dt;
                }
                
                int proj_count;
                Projectile* projs = projectiles.get_active(proj_count);
                for (int j = 0; j < proj_count; j++) {
                    if (projs[j].active) {
                        float pdx = projs[j].x - enemies[i].x;
                        float pdy = projs[j].y - enemies[i].y;
                        if (sqrtf(pdx*pdx + pdy*pdy) < enemies[i].size) {
                            enemies[i].health -= projs[j].damage;
                            projs[j].active = false;
                            if (enemies[i].health <= 0) {
                                enemies[i].active = false;
                            }
                        }
                    }
                }
            }
        }
        
        spawn_timer -= dt;
        if (spawn_timer <= 0 && enemy_count < MAX_ENEMIES) {
            float angle = (rand() % 628) / 100.0f;
            float dist = 400 + (rand() % 200);
            enemies[enemy_count++] = Enemy::generate_random(
                player_x + fast_cos(angle) * dist,
                player_y + fast_sin(angle) * dist
            );
            spawn_timer = 5.0f + (rand() % 500) / 100.0f;
        }
        
        for (int i = 0; i < enemy_count; i++) {
            if (!enemies[i].active) {
                enemies[i] = enemies[--enemy_count];
                i--;
            }
        }
        
        if (player_health <= 0) {
            player_health = 100;
            player_x = 800;
            player_y = 600;
            enemy_count = 0;
        }
        
        renderer->clear(0xFF1A1A2E);
        renderer->draw_world(level, player_x, player_y);
        
        for (int i = 0; i < enemy_count; i++) {
            renderer->draw_enemy(enemies[i], player_x, player_y);
        }
        
        int proj_count;
        Projectile* projs = projectiles.get_active(proj_count);
        for (int i = 0; i < proj_count; i++) {
            renderer->draw_projectile(projs[i], player_x, player_y);
        }
        
        renderer->draw_player(player_x, player_y, player_angle, player_x, player_y);
        renderer->draw_hud((int)player_health, current_weapon.ammo,
                         current_weapon.max_ammo, current_weapon);
        renderer->present();
        
        Sleep(1);
    }
    
    ShowCursor(TRUE);
    delete renderer;
    
    return 0;
}
