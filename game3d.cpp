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

#define SCREEN_W 640
#define SCREEN_H 480
#define MAP_SIZE 32
#define FOV 1.047197551f
#define NUM_RAYS SCREEN_W
#define MAX_SPRITES 128
#define MAX_ENEMIES 64
#define MAX_PARTICLES 256

#define FIXED_SHIFT 16
#define FIXED_ONE (1 << FIXED_SHIFT)
#define FLOAT_TO_FIXED(f) ((int32_t)((f) * FIXED_ONE))
#define FIXED_TO_FLOAT(x) ((float)(x) / FIXED_ONE)

inline int32_t fixed_mul(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> FIXED_SHIFT); }
inline int32_t fixed_div(int32_t a, int32_t b) { return (int32_t)(((int64_t)a << FIXED_SHIFT) / b); }

float fast_sin_table[360];
float fast_cos_table[360];

inline float fast_sin(float deg) {
    int i = ((int)deg) % 360;
    if (i < 0) i += 360;
    return fast_sin_table[i];
}

inline float fast_cos(float deg) {
    int i = ((int)deg) % 360;
    if (i < 0) i += 360;
    return fast_cos_table[i];
}

inline float fast_atan2(float y, float x) {
    if (x == 0) return (y > 0) ? 90 : 270;
    float angle = (float)(atan2(y, x) * 180.0f / 3.14159265f);
    if (angle < 0) angle += 360;
    return angle;
}

void init_tables() {
    for (int i = 0; i < 360; i++) {
        float rad = i * 3.14159265f / 180.0f;
        fast_sin_table[i] = sinf(rad);
        fast_cos_table[i] = cosf(rad);
    }
}

uint8_t perm[512];
uint8_t grad3d[512][3];

void init_perlin() {
    for (int i = 0; i < 256; i++) {
        perm[i] = i;
        float angle1 = (i * 2.0f * 3.14159265f) / 256.0f;
        float angle2 = ((i * 137.508f) * 2.0f * 3.14159265f) / 256.0f;
        grad3d[i][0] = (uint8_t)((fast_cos(angle1) + 1) * 127.5f);
        grad3d[i][1] = (uint8_t)((fast_sin(angle1) + 1) * 127.5f);
        grad3d[i][2] = (uint8_t)((fast_cos(angle2) + 1) * 127.5f);
    }
    for (int i = 255; i > 0; i--) {
        int j = rand() % (i + 1);
        uint8_t t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    memcpy(perm + 256, perm, 256);
}

float noise3d(float x, float y, float z) {
    int X = ((int)floorf(x)) & 255;
    int Y = ((int)floorf(y)) & 255;
    int Z = ((int)floorf(z)) & 255;
    x -= floorf(x); y -= floorf(y); z -= floorf(z);
    float u = x * x * (3 - 2 * x);
    float v = y * y * (3 - 2 * y);
    float w = z * z * (3 - 2 * z);
    int A = perm[X] + Y, AA = perm[A] + Z, AB = perm[A + 1] + Z;
    int B = perm[X + 1] + Y, BA = perm[B] + Z, BB = perm[B + 1] + Z;
    return 
        ((perm[AA] * u + perm[BA] * (1-u)) * (1-v) + (perm[AB] * u + perm[BB] * (1-u)) * v) * (1-w) +
        ((perm[AA + 1] * u + perm[BA + 1] * (1-u)) * (1-v) + (perm[AB + 1] * u + perm[BB + 1] * (1-u)) * v) * w;
}

struct Texture {
    int w, h;
    uint32_t* pixels;
    
    Texture(int wi = 0, int hi = 0) : w(wi), h(hi) {
        pixels = new uint32_t[w * h];
        memset(pixels, 0, w * h * 4);
    }
    
    void generate_brick(int seed, uint32_t c1, uint32_t c2, uint32_t c3) {
        srand(seed);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int bx = x / 16;
                int by = y / 8;
                bool offset = (by % 2) == 1;
                bool mx = ((x + (offset ? 8 : 0)) % 16) == 0;
                bool my = (y % 8) == 0;
                if (mx || my) {
                    int shade = noise3d(x * 0.3f, y * 0.3f, seed) * 30;
                    pixels[y * w + x] = c1 - (shade << 16) - (shade << 8) - shade;
                } else {
                    int shade = noise3d(x * 0.5f, y * 0.5f, seed) * 40;
                    pixels[y * w + x] = c2 - (shade << 16) - (shade << 8) - shade;
                }
            }
        }
    }
    
    void generate_metal(int seed) {
        srand(seed);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                float n = noise3d(x * 0.1f, y * 0.1f, seed * 0.01f);
                int v = (int)((n + 1) * 63);
                v = std::max(0, std::min(127, v));
                int rust = (int)(noise3d(x * 0.05f + 100, y * 0.05f, seed) * 50);
                if (rust > 20) v = (v * rust) / 70;
                pixels[y * w + x] = 0xFF000000 | (v << 16) | (v << 8) | v;
            }
        }
    }
    
    void generate_floor(int seed, uint32_t base_color) {
        srand(seed);
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int v = noise3d(x * 0.2f, y * 0.2f, seed) * 40;
                int r = ((base_color >> 16) & 0xFF) - v;
                int g = ((base_color >> 8) & 0xFF) - v;
                int b = (base_color & 0xFF) - v;
                r = std::max(0, std::min(255, r));
                g = std::max(0, std::min(255, g));
                b = std::max(0, std::min(255, b));
                pixels[y * w + x] = 0xFF000000 | (r << 16) | (g << 8) | b;
            }
        }
    }
    
    ~Texture() { delete[] pixels; }
};

struct Sprite {
    float x, y, z;
    float scale;
    int tex_id;
    bool active;
    int frame;
    float health;
    float max_health;
};

struct Enemy : Sprite {
    int type;
    float speed;
    float damage;
    float state_timer;
    int behavior;
    uint32_t color;
    float size;
    int anim_frame;
};

struct Particle {
    float x, y, z;
    float vx, vy, vz;
    float life;
    uint32_t color;
    bool active;
};

struct Weapon {
    char name[32];
    float damage;
    float fire_rate;
    float spread;
    float recoil;
    float projectile_speed;
    int ammo;
    int max_ammo;
    float reload_time;
    uint32_t color;
    int model_id;
    
    static Weapon pistol() {
        Weapon w;
        strcpy(w.name, "Pistol");
        w.damage = 25;
        w.fire_rate = 0.3f;
        w.spread = 2.0f;
        w.recoil = 5.0f;
        w.projectile_speed = 1000;
        w.ammo = w.max_ammo = 17;
        w.reload_time = 1.2f;
        w.color = 0xFFFFAA00;
        w.model_id = 0;
        return w;
    }
    
    static Weapon shotgun() {
        Weapon w;
        strcpy(w.name, "Shotgun");
        w.damage = 15;
        w.fire_rate = 0.8f;
        w.spread = 8.0f;
        w.recoil = 15.0f;
        w.projectile_speed = 800;
        w.ammo = w.max_ammo = 8;
        w.reload_time = 2.0f;
        w.color = 0xFFFF8844;
        w.model_id = 1;
        return w;
    }
    
    static Weapon chaingun() {
        Weapon w;
        strcpy(w.name, "Chaingun");
        w.damage = 12;
        w.fire_rate = 0.08f;
        w.spread = 5.0f;
        w.recoil = 3.0f;
        w.projectile_speed = 1200;
        w.ammo = w.max_ammo = 100;
        w.reload_time = 3.0f;
        w.color = 0xFF44FF44;
        w.model_id = 2;
        return w;
    }
};

struct Projectile {
    float x, y, z;
    float vx, vy, vz;
    float damage;
    bool active;
    uint32_t color;
    float life;
};

uint8_t map[MAP_SIZE * MAP_SIZE];
int map_wall_height[MAP_SIZE * MAP_SIZE];
float map_light[MAP_SIZE * MAP_SIZE];

Texture* wall_textures[4];
Texture* floor_tex;
Texture* ceiling_tex;
Texture* weapon_textures[3];
Texture* enemy_textures[3];

struct Renderer {
    HWND hwnd;
    HDC hdc, memDC;
    HBITMAP hBitmap;
    BITMAPINFO bmi;
    uint32_t pixels[SCREEN_W * SCREEN_H];
    float zbuffer[SCREEN_W];
    uint16_t depth_buffer[SCREEN_W];
    
    uint32_t frame_count;
    DWORD last_time;
    
    Renderer() : frame_count(0) {
        WNDCLASS wc = {0};
        wc.lpfnWndProc = DefWindowProc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = "KKRIEGER3D";
        RegisterClass(&wc);
        
        hwnd = CreateWindow("KKRIEGER3D", "KKRIEGER 3D - Pure Software FPS",
                            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                            CW_USEDEFAULT, CW_USEDEFAULT,
                            SCREEN_W + 16, SCREEN_H + 39,
                            NULL, NULL, wc.hInstance, NULL);
        
        hdc = GetDC(hwnd);
        memDC = CreateCompatibleDC(hdc);
        hBitmap = CreateCompatibleBitmap(hdc, SCREEN_W, SCREEN_H);
        SelectObject(memDC, hBitmap);
        
        memset(&bmi, 0, sizeof(BITMAPINFO));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = SCREEN_W;
        bmi.bmiHeader.biHeight = -SCREEN_H;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        
        last_time = GetTickCount();
    }
    
    ~Renderer() {
        DeleteObject(hBitmap);
        DeleteDC(memDC);
        ReleaseDC(hwnd, hdc);
        DestroyWindow(hwnd);
    }
    
    inline uint32_t shade(uint32_t color, float dist) {
        float shade = 1.0f - dist * 0.06f;
        shade = std::max(0.2f, std::min(1.0f, shade));
        int r = (int)(((color >> 16) & 0xFF) * shade);
        int g = (int)(((color >> 8) & 0xFF) * shade);
        int b = (int)((color & 0xFF) * shade);
        return 0xFF000000 | (r << 16) | (g << 8) | b;
    }
    
    inline uint32_t shade_color(uint8_t r, uint8_t g, uint8_t b, float dist) {
        float shade = 1.0f - dist * 0.06f;
        shade = std::max(0.2f, std::min(1.0f, shade));
        r = (uint8_t)(r * shade);
        g = (uint8_t)(g * shade);
        b = (uint8_t)(b * shade);
        return 0xFF000000 | (r << 16) | (g << 8) | b;
    }
    
    void clear() {
        int sky_h = SCREEN_H / 2;
        for (int y = 0; y < SCREEN_H; y++) {
            uint32_t* row = &pixels[y * SCREEN_W];
            if (y < sky_h) {
                float t = (float)y / sky_h;
                int r = (int)(30 * (1 - t) + 80 * t);
                int g = (int)(30 * (1 - t) + 60 * t);
                int bv = (int)(80 * (1 - t) + 20 * t);
                uint32_t c = 0xFF000000 | (r << 16) | (g << 8) | bv;
                for (int x = 0; x < SCREEN_W; x++) row[x] = c;
            } else {
                int gr = 60 + (y - sky_h) * 2;
                if (gr > 100) gr = 100;
                uint32_t c = 0xFF000000 | (gr << 16) | (gr << 8) | gr;
                for (int x = 0; x < SCREEN_W; x++) row[x] = c;
            }
        }
        for (int x = 0; x < SCREEN_W; x++) {
            zbuffer[x] = 999999.0f;
            depth_buffer[x] = 65535;
        }
    }
    
    void draw_vertical_line(int x, int top, int bottom, uint32_t color) {
        if (x < 0 || x >= SCREEN_W) return;
        top = std::max(0, top);
        bottom = std::min(SCREEN_H - 1, bottom);
        for (int y = top; y <= bottom; y++) {
            pixels[y * SCREEN_W + x] = color;
        }
    }
    
    void draw_vertical_line_textured(int x, int top, int bottom, 
                                      float tex_u, float tex_v_start, float tex_v_end,
                                      Texture* tex, float dist) {
        if (x < 0 || x >= SCREEN_W) return;
        if (bottom < 0 || top >= SCREEN_H) return;
        if (top < 0) {
            float clip = -top;
            tex_v_start += (tex_v_end - tex_v_start) * clip / (bottom - top);
            top = 0;
        }
        if (bottom >= SCREEN_H) bottom = SCREEN_H - 1;
        
        float step_v = (tex_v_end - tex_v_start) / (bottom - top);
        float v = tex_v_start;
        
        for (int y = top; y <= bottom; y++) {
            int tv = (int)(v * tex->h) & (tex->h - 1);
            int tu = (int)(tex_u * tex->w) & (tex->w - 1);
            pixels[y * SCREEN_W + x] = shade(tex->pixels[tv * tex->w + tu], dist);
            v += step_v;
        }
    }
    
    void draw_floor(int start_y, float player_x, float player_y, float player_angle) {
        for (int y = start_y; y < SCREEN_H; y++) {
            float row_dist = (SCREEN_H * 0.5f) / (y - SCREEN_H * 0.5f);
            if (row_dist <= 0) continue;
            
            float step_x = row_dist * fast_cos(player_angle + FOV * 0.5f - FOV * ((float)SCREEN_W / SCREEN_W));
            float step_y = row_dist * fast_sin(player_angle + FOV * 0.5f - FOV * ((float)SCREEN_W / SCREEN_W));
            
            int x0 = (int)(player_x + step_x * 0);
            int y0 = (int)(player_y + step_y * 0);
            
            int ldx = (int)(step_x * 65536);
            int ldy = (int)(step_y * 65536);
            
            uint32_t* row = &pixels[y * SCREEN_W];
            for (int x = 0; x < SCREEN_W; x++) {
                int fx = (x0 + (ldx * x >> 16)) & 63;
                int fy = (y0 + (ldy * x >> 16)) & 63;
                uint32_t c = shade(floor_tex->pixels[fy * floor_tex->w + fx], row_dist);
                row[x] = c;
            }
        }
    }
    
    void draw_ceiling(int end_y, float player_x, float player_y, float player_angle) {
        for (int y = end_y; y >= 0; y--) {
            float row_dist = (SCREEN_H * 0.5f) / (SCREEN_H * 0.5f - y);
            if (row_dist <= 0) continue;
            
            float step_x = row_dist * fast_cos(player_angle + FOV * 0.5f - FOV * ((float)SCREEN_W / SCREEN_W));
            float step_y = row_dist * fast_sin(player_angle + FOV * 0.5f - FOV * ((float)SCREEN_W / SCREEN_W));
            
            int x0 = (int)(player_x + step_x * 0);
            int y0 = (int)(player_y + step_y * 0);
            
            int ldx = (int)(step_x * 65536);
            int ldy = (int)(step_y * 65536);
            
            uint32_t* row = &pixels[y * SCREEN_W];
            for (int x = 0; x < SCREEN_W; x++) {
                int fx = (x0 + (ldx * x >> 16)) & 63;
                int fy = (y0 + (ldy * x >> 16)) & 63;
                uint32_t c = shade(ceiling_tex->pixels[fy * ceiling_tex->w + fx], row_dist);
                row[x] = c;
            }
        }
    }
    
    void draw_sprite(Sprite* spr, float player_x, float player_y, float player_angle) {
        float dx = spr->x - player_x;
        float dy = spr->y - player_y;
        float dist = sqrtf(dx * dx + dy * dy);
        if (dist < 0.1f) return;
        
        float angle_to_sprite = fast_atan2(dy, dx);
        float angle_diff = angle_to_sprite - player_angle;
        while (angle_diff > 180) angle_diff -= 360;
        while (angle_diff < -180) angle_diff += 360;
        
        if (abs(angle_diff) > FOV * 57.2957795f * 0.7f) return;
        
        int screen_x = (int)(SCREEN_W * 0.5f + angle_diff * SCREEN_W / (FOV * 57.2957795f));
        int sprite_h = (int)(SCREEN_H / dist * spr->scale);
        int sprite_w = sprite_h;
        
        int screen_y = (int)(SCREEN_H * 0.5f - sprite_h * 0.5f);
        
        Texture* tex = enemy_textures[spr->tex_id];
        
        for (int i = 0; i < sprite_w; i++) {
            int sx = screen_x + i - sprite_w / 2;
            if (sx < 0 || sx >= SCREEN_W) continue;
            
            float tex_u = (float)i / sprite_w;
            
            for (int j = 0; j < sprite_h; j++) {
                int sy = screen_y + j;
                if (sy < 0 || sy >= SCREEN_H) continue;
                
                float tex_v = (float)j / sprite_h;
                int tu = (int)(tex_u * tex->w);
                int tv = (int)(tex_v * tex->h);
                uint32_t c = tex->pixels[tv * tex->w + tu];
                if ((c & 0x00FFFFFF) != 0) {
                    pixels[sy * SCREEN_W + sx] = shade(c, dist);
                }
            }
        }
    }
    
    void draw_weapon(Weapon* wpn, float bob_x, float bob_y, int shoot_frame, float recoil) {
        int wpn_w = 200;
        int wpn_h = 150;
        int wpn_x = SCREEN_W / 2 - wpn_w / 2 + (int)bob_x;
        int wpn_y = SCREEN_H - wpn_h + (int)bob_y - (int)recoil;
        
        Texture* tex = weapon_textures[wpn->model_id];
        
        int scale_x = wpn_w / tex->w;
        int scale_y = wpn_h / tex->h;
        
        for (int y = 0; y < wpn_h; y++) {
            int sy = wpn_y + y;
            if (sy < 0 || sy >= SCREEN_H) continue;
            
            for (int x = 0; x < wpn_w; x++) {
                int sx = wpn_x + x;
                if (sx < 0 || sx >= SCREEN_W) continue;
                
                int tx = x / scale_x;
                int ty = y / scale_y;
                if (tx >= tex->w) tx = tex->w - 1;
                if (ty >= tex->h) ty = tex->h - 1;
                
                uint32_t c = tex->pixels[ty * tex->w + tx];
                if ((c & 0x00FFFFFF) != 0) {
                    int a = (c >> 24) & 0xFF;
                    uint32_t bg = pixels[sy * SCREEN_W + sx];
                    int r = ((c >> 16) & 0xFF);
                    int g = ((c >> 8) & 0xFF);
                    int b = (c & 0xFF);
                    int br = ((bg >> 16) & 0xFF);
                    int bg_g = ((bg >> 8) & 0xFF);
                    int bb = (bg & 0xFF);
                    int nr = (r * a + br * (255 - a)) / 255;
                    int ng = (g * a + bg_g * (255 - a)) / 255;
                    int nb = (b * a + bb * (255 - a)) / 255;
                    pixels[sy * SCREEN_W + sx] = 0xFF000000 | (nr << 16) | (ng << 8) | nb;
                }
            }
        }
    }
    
    void draw_hud(int health, int ammo, int max_ammo, int armor, Weapon* wpn, int score, int wave) {
        int hud_y = SCREEN_H - 80;
        
        for (int x = 0; x < 220; x++) {
            uint32_t* row = &pixels[hud_y * SCREEN_W + 10 + x];
            for (int y = 0; y < 60; y++) {
                if (y < 10 || y > 50 || x < 10 || x > 210) {
                    *row = 0xFF333333;
                } else {
                    *row = 0xFF111111;
                }
                row += SCREEN_W;
            }
        }
        
        int health_w = health * 180 / 100;
        uint32_t hc = health > 30 ? 0xFF00FF00 : 0xFFFF0000;
        for (int y = 0; y < 20; y++) {
            for (int x = 0; x < health_w; x++) {
                if (x < 190) pixels[(hud_y + 10 + y) * SCREEN_W + 20 + x] = hc;
            }
        }
        
        int armor_w = armor * 180 / 100;
        uint32_t ac = 0xFF0088FF;
        for (int y = 0; y < 15; y++) {
            for (int x = 0; x < armor_w && x < 190; x++) {
                pixels[(hud_y + 35 + y) * SCREEN_W + 20 + x] = ac;
            }
        }
        
        int ammo_w = ammo * 180 / max_ammo;
        uint32_t ammc = wpn->color;
        for (int y = 0; y < 20; y++) {
            for (int x = 0; x < ammo_w && x < 190; x++) {
                pixels[(hud_y + 10 + y) * SCREEN_W + SCREEN_W - 200 + x] = ammc;
            }
        }
        
        char ammo_text[32];
        sprintf(ammo_text, "%d/%d", ammo, max_ammo);
        
        char score_text[32];
        sprintf(score_text, "SCORE: %d", score);
        
        char wave_text[32];
        sprintf(wave_text, "WAVE: %d", wave);
    }
    
    void present() {
        SetDIBits(memDC, hBitmap, 0, SCREEN_H, pixels, &bmi, DIB_RGB_COLORS);
        BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, memDC, 0, 0, SRCCOPY);
        
        frame_count++;
        DWORD now = GetTickCount();
        if (now - last_time >= 1000) {
            SetWindowText(hwnd, "KKRIEGER 3D - Pure Software FPS");
            last_time = now;
        }
    }
};

void generate_map() {
    for (int y = 0; y < MAP_SIZE; y++) {
        for (int x = 0; x < MAP_SIZE; x++) {
            if (x == 0 || y == 0 || x == MAP_SIZE-1 || y == MAP_SIZE-1) {
                map[y * MAP_SIZE + x] = 1 + (rand() % 4);
            } else if ((rand() % 10) == 0) {
                map[y * MAP_SIZE + x] = 1 + (rand() % 4);
            } else {
                map[y * MAP_SIZE + x] = 0;
            }
            map_wall_height[y * MAP_SIZE + x] = 1;
            map_light[y * MAP_SIZE + x] = 1.0f;
        }
    }
    
    for (int y = 5; y < MAP_SIZE - 5; y += 6) {
        for (int x = 5; x < MAP_SIZE - 5; x += 6) {
            if (rand() % 3 == 0) {
                int pillar_type = 1 + (rand() % 3);
                for (int py = 0; py < 2; py++) {
                    for (int px = 0; px < 2; px++) {
                        int wx = x + px;
                        int wy = y + py;
                        if (wx > 0 && wx < MAP_SIZE-1 && wy > 0 && wy < MAP_SIZE-1) {
                            map[wy * MAP_SIZE + wx] = pillar_type;
                            map_wall_height[wy * MAP_SIZE + wx] = 3;
                        }
                    }
                }
            }
        }
    }
    
    map[8 * MAP_SIZE + 8] = 0;
    map[8 * MAP_SIZE + 9] = 0;
    map[9 * MAP_SIZE + 8] = 0;
    map[9 * MAP_SIZE + 9] = 0;
}

void init_textures() {
    for (int i = 0; i < 4; i++) {
        wall_textures[i] = new Texture(64, 64);
        switch(i) {
            case 0: wall_textures[i]->generate_brick(1000 + i, 0xFF664422, 0xFF553311, 0xFF443300); break;
            case 1: wall_textures[i]->generate_brick(2000 + i, 0xFF446688, 0xFF335577, 0xFF224466); break;
            case 2: wall_textures[i]->generate_metal(3000 + i); break;
            case 3: wall_textures[i]->generate_brick(4000 + i, 0xFF886644, 0xFF775533, 0xFF664422); break;
        }
    }
    
    floor_tex = new Texture(64, 64);
    floor_tex->generate_floor(5000, 0xFF553322);
    
    ceiling_tex = new Texture(64, 64);
    ceiling_tex->generate_floor(6000, 0xFF223344);
    
    for (int i = 0; i < 3; i++) {
        weapon_textures[i] = new Texture(64, 64);
        for (int y = 0; y < 64; y++) {
            for (int x = 0; x < 64; x++) {
                uint32_t c = 0;
                switch(i) {
                    case 0:
                        if (x >= 20 && x <= 44 && y >= 10 && y <= 54) {
                            c = 0xFF886644;
                            if (x < 24 || x > 40 || y < 14 || y > 50) c = 0;
                            if (y > 48 && y < 54 && x > 30 && x < 38) c = 0xFF444444;
                        }
                        break;
                    case 1:
                        if (x >= 15 && x <= 48 && y >= 8 && y <= 56) {
                            c = 0xFF886644;
                            if (x < 19 || x > 44 || y < 12 || y > 52) c = 0;
                            if (x < 25 && y > 45) c = 0xFF444444;
                            if (x >= 25 && x <= 30 && y >= 10 && y <= 20) c = 0xFF444444;
                        }
                        break;
                    case 2:
                        if (x >= 10 && x <= 54 && y >= 5 && y <= 59) {
                            c = 0xFF556655;
                            if (x < 14 || x > 50 || y < 9 || y > 55) c = 0;
                            if (y >= 15 && y <= 25 && x >= 30 && x <= 35) c = 0xFF444444;
                        }
                        break;
                }
                weapon_textures[i]->pixels[y * 64 + x] = c;
            }
        }
    }
    
    for (int i = 0; i < 3; i++) {
        enemy_textures[i] = new Texture(64, 64);
        for (int y = 0; y < 64; y++) {
            for (int x = 0; x < 64; x++) {
                uint32_t c = 0;
                float cx = x - 32, cy = y - 32;
                float dist = sqrtf(cx*cx + cy*cy);
                
                if (dist < 28) {
                    switch(i) {
                        case 0:
                            c = 0xFFAA3333;
                            if (dist > 24) c = 0xFF881111;
                            if (dist > 26) c = 0;
                            if (abs(cx) < 8 && cy < 0 && dist < 12) c = 0xFFFF0000;
                            if (dist < 4) c = 0xFF222222;
                            break;
                        case 1:
                            c = 0xFF33AA33;
                            if (dist > 25) c = 0xFF118811;
                            if (dist > 27) c = 0;
                            if (abs(cx) < 10 && cy < 0 && dist < 15) c = 0xFFFFFF00;
                            if (dist < 5) c = 0xFF222222;
                            break;
                        case 2:
                            c = 0xFF3333AA;
                            if (dist > 26) c = 0xFF111188;
                            if (dist > 28) c = 0;
                            if (abs(cx) < 6 && cy < 0 && dist < 10) c = 0xFF00FFFF;
                            if (dist < 3) c = 0xFF222222;
                            break;
                    }
                }
                enemy_textures[i]->pixels[y * 64 + x] = c;
            }
        }
    }
}

Enemy g_enemies[MAX_ENEMIES];

Enemy* spawn_enemy(float x, float y, int type) {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!g_enemies[i].active) {
            g_enemies[i].x = x;
            g_enemies[i].y = y;
            g_enemies[i].z = 0;
            g_enemies[i].tex_id = type;
            g_enemies[i].active = true;
            g_enemies[i].behavior = rand() % 3;
            g_enemies[i].state_timer = 2.0f;
            g_enemies[i].anim_frame = 0;
            
            switch(type) {
                case 0:
                    g_enemies[i].health = g_enemies[i].max_health = 50;
                    g_enemies[i].speed = 60;
                    g_enemies[i].damage = 5;
                    g_enemies[i].scale = 0.8f;
                    g_enemies[i].color = 0xFFFF3333;
                    break;
                case 1:
                    g_enemies[i].health = g_enemies[i].max_health = 30;
                    g_enemies[i].speed = 100;
                    g_enemies[i].damage = 3;
                    g_enemies[i].scale = 0.6f;
                    g_enemies[i].color = 0xFF33FF33;
                    break;
                case 2:
                    g_enemies[i].health = g_enemies[i].max_health = 80;
                    g_enemies[i].speed = 40;
                    g_enemies[i].damage = 10;
                    g_enemies[i].scale = 1.0f;
                    g_enemies[i].color = 0xFF3333FF;
                    break;
            }
            return &g_enemies[i];
        }
    }
    return nullptr;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    init_tables();
    init_perlin();
    srand((unsigned int)time(nullptr));
    
    generate_map();
    init_textures();
    
    Renderer renderer;
    
    float player_x = 8.5f, player_y = 8.5f, player_z = 0;
    float player_angle = 0;
    float player_health = 100;
    float player_armor = 0;
    float move_speed = 150;
    
    Weapon weapons[3] = { Weapon::pistol(), Weapon::shotgun(), Weapon::chaingun() };
    int current_weapon = 0;
    float fire_cooldown = 0;
    float reload_timer = 0;
    bool reloading = false;
    float recoil = 0;
    
    static Projectile projectiles[256];
    for (int i = 0; i < 256; i++) projectiles[i].active = false;
    
    Particle particles[MAX_PARTICLES];
    for (int i = 0; i < MAX_PARTICLES; i++) particles[i].active = false;
    
    int score = 0;
    int wave = 1;
    int enemies_to_spawn = 5;
    float spawn_timer = 0;
    
    float bob_timer = 0;
    float bob_x = 0, bob_y = 0;
    
    int shoot_frame = 0;
    
    for (int i = 0; i < enemies_to_spawn; i++) {
        float angle = (rand() % 628) / 100.0f;
        float dist = 8 + rand() % 10;
        spawn_enemy(player_x + fast_cos(angle) * dist, player_y + fast_sin(angle) * dist, rand() % 3);
    }
    
    ShowCursor(FALSE);
    
    bool running = true;
    MSG msg;
    DWORD last_time = GetTickCount();
    bool mouse_down = false;
    bool shooting = false;
    int shoot_count = 0;
    
    while (running) {
        DWORD current_time = GetTickCount();
        float dt = (current_time - last_time) / 1000.0f;
        last_time = current_time;
        if (dt > 0.05f) dt = 0.05f;
        
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT || msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                running = false;
            }
            if (msg.message == WM_KEYDOWN) {
                if (msg.wParam == 'R' && !reloading) {
                    reloading = true;
                    reload_timer = weapons[current_weapon].reload_time;
                }
                if (msg.wParam >= '1' && msg.wParam <= '3') {
                    current_weapon = msg.wParam - '1';
                    reloading = false;
                }
                if (msg.wParam == VK_SPACE) {
                    if (!reloading && weapons[current_weapon].ammo == 0) {
                        reloading = true;
                        reload_timer = weapons[current_weapon].reload_time;
                    }
                }
            }
            if (msg.message == WM_LBUTTONDOWN) mouse_down = true;
            if (msg.message == WM_LBUTTONUP) { mouse_down = false; shooting = false; }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        
        POINT mouse;
        GetCursorPos(&mouse);
        float dx = (float)(mouse.x - SCREEN_W / 2);
        player_angle += dx * 0.2f * dt * 10;
        SetCursorPos(SCREEN_W / 2, SCREEN_H / 2);
        
        float move_x = 0, move_y = 0;
        if (GetAsyncKeyState('W') & 0x8000) { move_x += fast_cos(player_angle); move_y += fast_sin(player_angle); }
        if (GetAsyncKeyState('S') & 0x8000) { move_x -= fast_cos(player_angle); move_y -= fast_sin(player_angle); }
        if (GetAsyncKeyState('A') & 0x8000) { move_x += fast_cos(player_angle - 90); move_y += fast_sin(player_angle - 90); }
        if (GetAsyncKeyState('D') & 0x8000) { move_x += fast_cos(player_angle + 90); move_y += fast_sin(player_angle + 90); }
        
        if (move_x != 0 || move_y != 0) {
            float len = sqrtf(move_x*move_x + move_y*move_y);
            move_x /= len;
            move_y /= len;
            
            float new_x = player_x + move_x * move_speed * dt;
            float new_y = player_y + move_y * move_speed * dt;
            
            int map_x = (int)new_x;
            int map_y = (int)new_y;
            if (map_x >= 0 && map_x < MAP_SIZE && map_y >= 0 && map_y < MAP_SIZE) {
                if (map[map_y * MAP_SIZE + map_x] == 0) {
                    player_x = new_x;
                    player_y = new_y;
                    bob_timer += dt * 10;
                    bob_x = fast_sin(bob_timer) * 5;
                    bob_y = fabsf(fast_sin(bob_timer * 2)) * 3;
                }
            }
        }
        
        if (fire_cooldown > 0) fire_cooldown -= dt;
        if (reloading) {
            reload_timer -= dt;
            if (reload_timer <= 0) {
                weapons[current_weapon].ammo = weapons[current_weapon].max_ammo;
                reloading = false;
            }
        }
        
        if (recoil > 0) recoil -= dt * 50;
        if (recoil < 0) recoil = 0;
        
        Weapon* wpn = &weapons[current_weapon];
        if (mouse_down && !reloading && fire_cooldown <= 0 && wpn->ammo > 0) {
            shooting = true;
            shoot_count++;
            wpn->ammo--;
            fire_cooldown = wpn->fire_rate;
            recoil += wpn->recoil;
            shoot_frame = 5;
            
            int pellets = (current_weapon == 1) ? 5 : 1;
            for (int p = 0; p < pellets; p++) {
                float spread = ((rand() % 100) - 50) / 50.0f * wpn->spread;
                float angle = player_angle + spread;
                
                for (int i = 0; i < 256; i++) {
                    if (!projectiles[i].active) {
                        projectiles[i].x = player_x;
                        projectiles[i].y = player_y;
                        projectiles[i].z = player_z;
                        projectiles[i].vx = fast_cos(angle) * wpn->projectile_speed;
                        projectiles[i].vy = fast_sin(angle) * wpn->projectile_speed;
                        projectiles[i].vz = 0;
                        projectiles[i].damage = wpn->damage;
                        projectiles[i].active = true;
                        projectiles[i].color = wpn->color;
                        projectiles[i].life = 2.0f;
                        break;
                    }
                }
            }
        }
        
        for (int i = 0; i < 256; i++) {
            if (projectiles[i].active) {
                projectiles[i].x += projectiles[i].vx * dt;
                projectiles[i].y += projectiles[i].vy * dt;
                projectiles[i].z += projectiles[i].vz * dt;
                projectiles[i].life -= dt;
                
                int mx = (int)projectiles[i].x;
                int my = (int)projectiles[i].y;
                if (mx < 0 || mx >= MAP_SIZE || my < 0 || my >= MAP_SIZE || 
                    map[my * MAP_SIZE + mx] != 0 || projectiles[i].life <= 0) {
                    projectiles[i].active = false;
                }
                
                for (int e = 0; e < MAX_ENEMIES; e++) {
                    Enemy* enemy = &g_enemies[e];
                    if (enemy->active) {
                        float dx = projectiles[i].x - enemy->x;
                        float dy = projectiles[i].y - enemy->y;
                        if (sqrtf(dx*dx + dy*dy) < 0.5f) {
                            enemy->health -= projectiles[i].damage;
                            projectiles[i].active = false;
                            
                            for (int p = 0; p < 8; p++) {
                                for (int k = 0; k < MAX_PARTICLES; k++) {
                                    if (!particles[k].active) {
                                        particles[k].x = enemy->x;
                                        particles[k].y = enemy->y;
                                        particles[k].z = 0;
                                        particles[k].vx = (rand() % 200 - 100);
                                        particles[k].vy = (rand() % 200 - 100);
                                        particles[k].vz = (rand() % 100);
                                        particles[k].life = 0.5f;
                                        particles[k].color = 0xFFFF0000;
                                        particles[k].active = true;
                                        break;
                                    }
                                }
                            }
                            
                            if (enemy->health <= 0) {
                                enemy->active = false;
                                score += 100;
                            }
                            break;
                        }
                    }
                }
            }
        }
        
        for (int i = 0; i < MAX_PARTICLES; i++) {
            if (particles[i].active) {
                particles[i].x += particles[i].vx * dt;
                particles[i].y += particles[i].vy * dt;
                particles[i].z += particles[i].vz * dt;
                particles[i].life -= dt;
                if (particles[i].life <= 0) particles[i].active = false;
            }
        }
        
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy* enemy = &g_enemies[i];
            if (enemy->active) {
                enemy->state_timer -= dt;
                if (enemy->state_timer <= 0) {
                    enemy->behavior = rand() % 3;
                    enemy->state_timer = 2.0f;
                }
                
                float edx = player_x - enemy->x;
                float edy = player_y - enemy->y;
                float edist = sqrtf(edx*edx + edy*edy);
                
                if (edist > 0.1f) {
                    edx /= edist;
                    edy /= edist;
                    
                    float espeed = enemy->speed;
                    if (enemy->behavior == 1) espeed *= 1.5f;
                    if (enemy->behavior == 2 && edist < 3) espeed *= -0.5f;
                    
                    float new_x = enemy->x + edx * espeed * dt;
                    float new_y = enemy->y + edy * espeed * dt;
                    
                    int mx = (int)new_x;
                    int my = (int)new_y;
                    if (mx >= 0 && mx < MAP_SIZE && my >= 0 && my < MAP_SIZE) {
                        if (map[my * MAP_SIZE + mx] == 0) {
                            enemy->x = new_x;
                            enemy->y = new_y;
                        }
                    }
                    
                    if (edist < 0.8f) {
                        player_health -= enemy->damage * dt;
                    }
                }
                
                enemy->anim_frame = (enemy->anim_frame + (int)(dt * 10)) % 4;
            }
        }
        
        spawn_timer -= dt;
        int alive_count = 0;
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (g_enemies[i].active) alive_count++;
        }
        
        if (spawn_timer <= 0 && alive_count < 10) {
            float sangle = (rand() % 628) / 100.0f;
            float sdist = 10 + rand() % 5;
            spawn_enemy(player_x + fast_cos(sangle) * sdist, player_y + fast_sin(sangle) * sdist, rand() % 3);
            spawn_timer = 3.0f;
        }
        
        if (player_health <= 0) {
            player_health = 100;
            player_x = 8.5f;
            player_y = 8.5f;
            wave = 1;
            enemies_to_spawn = 5;
            for (int i = 0; i < MAX_ENEMIES; i++) {
                g_enemies[i].active = false;
            }
        }
        
        if (alive_count == 0) {
            wave++;
            enemies_to_spawn += 3;
            for (int i = 0; i < enemies_to_spawn; i++) {
                float angle = (rand() % 628) / 100.0f;
                float dist = 10 + rand() % 5;
                spawn_enemy(player_x + fast_cos(angle) * dist, player_y + fast_sin(angle) * dist, rand() % 3);
            }
        }
        
        renderer.clear();
        
        float half_fov = FOV * 0.5f;
        float start_angle = player_angle - half_fov;
        
        for (int i = 0; i < NUM_RAYS; i++) {
            float ray_angle = start_angle + (float)i / NUM_RAYS * FOV;
            
            float ray_dx = fast_cos(ray_angle);
            float ray_dy = fast_sin(ray_angle);
            
            float t = 0;
            float step = 0.02f;
            int hit_wall = 0;
            float wall_x;
            float wall_y;
            
            while (t < 30) {
                wall_x = player_x + ray_dx * t;
                wall_y = player_y + ray_dy * t;
                
                int map_x = (int)wall_x;
                int map_y = (int)wall_y;
                
                if (map_x < 0 || map_x >= MAP_SIZE || map_y < 0 || map_y >= MAP_SIZE) {
                    hit_wall = 1;
                    break;
                }
                
                if (map[map_y * MAP_SIZE + map_x] != 0) {
                    hit_wall = map[map_y * MAP_SIZE + map_x];
                    break;
                }
                t += step;
            }
            
            float perp_dist = t * fast_cos(ray_angle - player_angle);
            renderer.zbuffer[i] = perp_dist;
            
            if (perp_dist > 0) {
                int line_height = (int)(SCREEN_H / perp_dist);
                int wall_h = line_height * map_wall_height[(int)wall_y * MAP_SIZE + (int)wall_x];
                
                int draw_start = SCREEN_H / 2 - wall_h / 2;
                int draw_end = SCREEN_H / 2 + wall_h / 2;
                
                float tex_u = wall_x - (int)wall_x;
                if (fabsf(ray_dx) < 0.001f) tex_u = wall_y - (int)wall_y;
                if (tex_u < 0) tex_u += 1.0f;
                
                int tex_idx = hit_wall - 1;
                if (tex_idx < 0) tex_idx = 0;
                if (tex_idx >= 4) tex_idx = 3;
                
                Texture* wall_tex = wall_textures[tex_idx];
                renderer.draw_vertical_line_textured(i, 0, SCREEN_H, tex_u, 0, 1, wall_tex, perp_dist);
                
                renderer.draw_vertical_line(i, 0, draw_start, 0xFF1A1A2E);
                renderer.draw_vertical_line(i, draw_end, SCREEN_H, 0xFF333333);
            }
        }
        
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy* enemy = &g_enemies[i];
            if (enemy->active) {
                Sprite spr;
                spr.x = enemy->x;
                spr.y = enemy->y;
                spr.z = 0;
                spr.scale = enemy->scale;
                spr.tex_id = enemy->tex_id;
                renderer.draw_sprite(&spr, player_x, player_y, player_angle);
            }
        }
        
        for (int i = 0; i < MAX_PARTICLES; i++) {
            if (particles[i].active) {
                Sprite spr;
                spr.x = particles[i].x;
                spr.y = particles[i].y;
                spr.z = particles[i].z;
                spr.scale = 0.1f;
                spr.tex_id = 0;
            }
        }
        
        renderer.draw_weapon(wpn, bob_x, bob_y, shoot_frame, recoil);
        
        if (reloading) {
            int bar_w = 200;
            int bar_x = SCREEN_W / 2 - bar_w / 2;
            int bar_y = SCREEN_H / 2 + 50;
            float prog = 1.0f - (reload_timer / wpn->reload_time);
            
            for (int x = 0; x < bar_w; x++) {
                for (int y = 0; y < 10; y++) {
                    if (x < bar_w * prog) {
                        renderer.pixels[(bar_y + y) * SCREEN_W + bar_x + x] = 0xFF00FF00;
                    } else {
                        renderer.pixels[(bar_y + y) * SCREEN_W + bar_x + x] = 0xFF333333;
                    }
                }
            }
        }
        
        renderer.draw_hud((int)player_health, wpn->ammo, wpn->max_ammo, (int)player_armor, wpn, score, wave);
        
        renderer.present();
        
        Sleep(1);
    }
    
    ShowCursor(TRUE);
    
    for (int i = 0; i < 4; i++) delete wall_textures[i];
    delete floor_tex;
    delete ceiling_tex;
    for (int i = 0; i < 3; i++) {
        delete weapon_textures[i];
        delete enemy_textures[i];
    }
    
    return 0;
}
