#include <iostream>
#include <unordered_set>
#include <algorithm>
#include <array>
#include <vector>
#include <random>
#include <format>

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <glm/glm.hpp>

using namespace glm;

constexpr u32 MAZE_WIDTH = 15;
constexpr u32 MAP_WIDTH = MAZE_WIDTH * 2 + 1;

std::array<u8, MAP_WIDTH * MAP_WIDTH> map;

i32 windowWidth;
i32 windowHeight;

f32 fov = 75;

vec2 playerPos = {1.5, 1.5};
f32 playerAngle;

f32 moveSpeed = 2;
f32 turnSpeed = 180;
f32 mouseSensitivity = 0.5;
f32 playerRadius = 0.2;

f32 blockHeight = 1.0;

std::unordered_set<SDL_Keycode> keysDown;
std::array<SDL_Texture*, 4> textures = {};

SDL_Window* window;
SDL_Renderer* renderer;

inline bool InBounds(i32 val)
{
    return val >= 0 && val < MAP_WIDTH;
}

inline bool InBounds(ivec2 val)
{
    return InBounds(val.x) && InBounds(val.y);
}

struct RayHit
{
    f32 distance;
    f32 texCoord;
    u8 cell;
};

RayHit TraceRay(vec2 origin, f32 angle)
{
    vec2 dir = {cos(angle), sin(angle)};
    ivec2 step = sign(dir);
    ivec2 gridPos = floor(origin);
    vec2 stepSize =
    {
        sqrt(1 + pow(dir.y / dir.x, 2)),
        sqrt(1 + pow(dir.x / dir.y, 2))
    };

    vec2 rayLength;
    vec2 frac = origin - vec2{gridPos};

    if (dir.x < 0)
    {
        rayLength.x = frac.x * stepSize.x;
    }
    else
    {
        rayLength.x = (1 - frac.x) * stepSize.x;
    }
    if (dir.y < 0)
    {
        rayLength.y = frac.y * stepSize.y;
    }
    else
    {
        rayLength.y = (1 - frac.y) * stepSize.y;
    }

    f32 distance;
    f32 hitCoord;

    for (u32 i = 0; i < 2 * MAP_WIDTH - 1; i++)
    {
        if (rayLength.x < rayLength.y)
        {
            gridPos.x += step.x;
            distance = rayLength.x;
            hitCoord = origin.y + distance * dir.y;
            rayLength.x += stepSize.x;
        }
        else
        {
            gridPos.y += step.y;
            distance = rayLength.y;
            hitCoord = origin.x + distance * dir.x;
            rayLength.y += stepSize.y;
        }

        if (InBounds(gridPos))
        {
            u8 cell = map[gridPos.y * MAP_WIDTH + gridPos.x];
            if (cell != 0)
            {
                f32 texCoord = fract(hitCoord);
                return {distance, texCoord, cell};
            }
        }
    }

    return {0, 0, 0};
}

vec2 TransformPoint(vec2 point, vec2 viewPos, f32 viewAngle)
{
    // return point;
    vec2 rotated
    {
        point.x * cos(viewAngle) - point.y * sin(viewAngle),
        point.x * sin(viewAngle) + point.y * cos(viewAngle)
    };
    vec2 translated = rotated + viewPos;
    return translated;
}

void DrawTextureRow(vec2 srcA, vec2 srcB, u32 dstHeight, u32 texId)
{
    constexpr std::array<u32, 6> floorIndex = {0, 1, 2, 1, 2, 3};
    constexpr std::array<SDL_FColor, 4> floorColor =
    {
        SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f},
        SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f},
        SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f},
        SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f}
    };

    std::array<f32, 8> floorPos
    {
        0, (f32)dstHeight,
        (f32)windowWidth, (f32)dstHeight,
        0, (f32)dstHeight + 1,
        (f32)windowWidth, (f32)dstHeight + 1
    };

    SDL_Texture* texture = textures[texId];

    f32 offset = 0.5 / texture->w;

    std::array<vec2, 4> floorUV
    {
        srcA - offset, srcB - offset,
        srcA - offset, srcB - offset
    };

    SDL_RenderGeometryRaw(
        renderer, texture,
        floorPos.data(), 8,
        floorColor.data(), sizeof(SDL_FColor),
        (f32*)floorUV.data(), 8,
        4,
        floorIndex.data(), 6, 4);
}

void DrawView(vec2 pos, f32 angle)
{
    f32 planeHeight = 2 * tan(radians(fov / 2));
    f32 planeWidth = planeHeight * windowWidth / windowHeight;

    for (u32 i = 0; i < windowHeight / 2; i++)
    {
        f32 height = planeHeight * (1 - 2 * (f32)i / windowHeight);
        if (height != 0)
        {
            f32 distance = blockHeight / height;
            vec2 a = TransformPoint({distance, -4 * distance / planeWidth}, pos, angle);
            vec2 b = TransformPoint({distance, 4 * distance / planeWidth}, pos, angle);

            DrawTextureRow(a, b, windowHeight - i, 2);
        }
    }

    for (u32 i = 0; i < windowWidth; i++)
    {
        f32 rayAngle = atan(planeWidth * ((f32)i / windowWidth - 0.5));
        RayHit hit = TraceRay(pos, rayAngle + angle);
        if (hit.cell != 0)
        {
            f32 height = (blockHeight / (hit.distance * cos(rayAngle) * planeHeight)) * windowHeight;

            SDL_Texture* texture = textures[hit.cell];

            SDL_FRect srcRect = {(hit.texCoord * texture->w) - 0.5f, 0, 1, (f32)texture->h};
            SDL_FRect destRect = {(f32)i, windowHeight / 2 - height / 2, 1, height};

            SDL_RenderTexture(renderer, texture, &srcRect, &destRect);
        }
    }
}

void DrawMap()
{
    vec2 padding =
    {
        max((windowWidth - windowHeight) / 2, 0),
        max((windowHeight - windowWidth) / 2, 0)
    };

    f32 cellScale = (f32)min(windowHeight, windowWidth) / MAP_WIDTH;

    for (u32 x = 0; x < MAP_WIDTH; x++)
    {
        for (u32 y = 0; y < MAP_WIDTH; y++)
        {
            u8 cell = map[x + y * MAP_WIDTH];
            if (cell != 0)
            {
                SDL_Texture* texture = textures[cell];

                SDL_FRect rect = {x * cellScale + padding.x, y * cellScale + padding.y, cellScale, cellScale};
                SDL_RenderTexture(renderer, texture, nullptr, &rect);
            }
        }
    }

    vec2 playerMapPos = playerPos * cellScale + padding;

    SDL_FRect playerRect =
    {
        playerMapPos.x - playerRadius * cellScale,
        playerMapPos.y - playerRadius * cellScale,
        playerRadius * 2 * cellScale,
        playerRadius * 2 * cellScale
    };
    SDL_SetRenderDrawColor(renderer, 0xff, 0, 0, 0xff);
    SDL_RenderFillRect(renderer, &playerRect);

    SDL_SetRenderDrawColor(renderer, 0, 0xff, 0, 0xff);
    SDL_RenderLine(
        renderer,
        playerMapPos.x,
        playerMapPos.y,
        playerMapPos.x + cos(playerAngle) * cellScale,
        playerMapPos.y + sin(playerAngle) * cellScale);
}

void LoadTexture(const char* filename, size_t index)
{
    std::string path = std::format("../textures/{}.png", filename);
    SDL_Surface* surface = IMG_Load(path.c_str());
    if (surface == nullptr)
    {
        std::cerr << "Failed to load image at " << filename << "! SDL_Error: " << SDL_GetError() << std::endl;
        return;
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture == nullptr)
    {
        std::cerr << "Failed to create texture from " << filename << "! SDL_Error: " << SDL_GetError() << std::endl;
        return;
    }

    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

    textures[index] = texture;
}

struct MazeEdge
{
    ivec2 pos;
    bool horizontal;
};

u32 Find(ivec2 node, std::array<u32, MAZE_WIDTH * MAZE_WIDTH>& reps)
{
    u32 end = node.x + node.y * MAZE_WIDTH;
    u32 current = end;
    while (current != reps[current])
    {
        current = reps[current];
    }

    u32 next = reps[end];
    while (end != next)
    {
        reps[end] = current;
        end = next;
        next = reps[end];
    }

    return current;
}

void GenerateMap(u64 seed)
{
    std::ranges::fill(map, 1);

    for (u32 x = 1; x < MAP_WIDTH; x += 2)
    {
        for (u32 y = 1; y < MAP_WIDTH; y += 2)
        {
            map[y * MAP_WIDTH + x] = 0;
        }
    }

    std::vector<MazeEdge> edges;
    edges.reserve(2 * MAZE_WIDTH * (MAZE_WIDTH - 1));
    std::array<u32, MAZE_WIDTH * MAZE_WIDTH> reps;

    for (u32 x = 0; x < MAZE_WIDTH; x++)
    {
        for (u32 y = 0; y < MAZE_WIDTH; y++)
        {
            u32 index = x + y * MAZE_WIDTH;
            reps[index] = index;
            if (x < MAZE_WIDTH - 1)
            {
                edges.emplace_back(vec2{x, y}, true);
            }
            if (y < MAZE_WIDTH - 1)
            {
                edges.emplace_back(vec2{x, y}, false);
            }
        }
    }

    std::mt19937_64 gen{seed};
    std::ranges::shuffle(edges, gen);

    u32 paths = 0;

    while (paths < MAZE_WIDTH * MAZE_WIDTH - 1)
    {
        MazeEdge edge = edges.back();
        edges.pop_back();
        ivec2 nodeA = edge.pos;
        ivec2 offset = edge.horizontal ? ivec2{1, 0} : ivec2{0, 1};
        ivec2 nodeB = edge.pos + offset;
        u32 repA = Find(nodeA, reps);
        u32 repB = Find(nodeB, reps);
        if (repA != repB)
        {
            paths++;
            reps[repA] = repB;
            ivec2 wallPos = nodeA * 2 + 1 + offset;
            map[wallPos.x + wallPos.y * MAP_WIDTH] = 0;
        }
    }
}

vec2 WallCollide(vec2 pos, f32 radius)
{
    f32 front = pos.x + radius;
    f32 back = pos.x - radius;
    f32 right = pos.y + radius;
    f32 left = pos.y - radius;

    vec2 eject{};

    f32 padding = (1.0 / 2048.0);

    if (InBounds(floor(front)) && InBounds(floor(right)) &&
        map[(i32)floor(front) + (i32)floor(right) * MAP_WIDTH] != 0)
    {
        eject.x = -fract(front) - padding;
        eject.y = -fract(right) - padding;
    }
    if (InBounds(floor(front)) && InBounds(floor(left)) &&
        map[(i32)floor(front) + (i32)floor(left) * MAP_WIDTH] != 0)
    {
        eject.x = -fract(front) - padding;
        eject.y = 1 - fract(left) + padding;
    }
    if (InBounds(floor(back)) && InBounds(floor(right)) &&
        map[(i32)floor(back) + (i32)floor(right) * MAP_WIDTH] != 0)
    {
        eject.x = 1 - fract(back) + padding;
        eject.y = -fract(right) - padding;
    }
    if (InBounds(floor(back)) && InBounds(floor(left)) &&
        map[(i32)floor(back) + (i32)floor(left) * MAP_WIDTH] != 0)
    {
        eject.x = 1 - fract(back) + padding;
        eject.y = 1 - fract(left) + padding;
    }

    return eject;
}

void MovePlayer(f32 delta)
{
    vec2 playerForward = {cos(playerAngle), sin(playerAngle)};
    vec2 playerRight = {-sin(playerAngle), cos(playerAngle)};

    vec2 moveDir{};

    if (keysDown.contains(SDLK_W))
    {
        moveDir += playerForward;
    }
    if (keysDown.contains(SDLK_S))
    {
        moveDir -= playerForward;
    }
    if (keysDown.contains(SDLK_D))
    {
        moveDir += playerRight;
    }
    if (keysDown.contains(SDLK_A))
    {
        moveDir -= playerRight;
    }

    if (moveDir.x != 0 && moveDir.y != 0)
    {
        moveDir = normalize(moveDir);
    }

    vec2 move = moveDir * moveSpeed * delta;

    playerPos.x += move.x;
    vec2 xCollide = WallCollide(playerPos, playerRadius);
    playerPos.x += xCollide.x;

    playerPos.y += move.y;
    vec2 yCollide = WallCollide(playerPos, playerRadius);
    playerPos.y += yCollide.y;

    if (keysDown.contains(SDLK_E))
    {
        playerAngle += radians(turnSpeed * delta);
    }

    if (keysDown.contains(SDLK_Q))
    {
        playerAngle -= radians(turnSpeed * delta);
    }

    f32 mouseX;
    f32 mouseY;
    SDL_GetRelativeMouseState(&mouseX, &mouseY);

    playerAngle += radians(mouseX * mouseSensitivity);
}

i32 main()
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS))
    {
        std::cerr << "SDL could not initialize! SDL_Error: " << SDL_GetError() << std::endl;
        return 1;
    }

    window = SDL_CreateWindow("Raycaster", 1920, 1080, SDL_WINDOW_RESIZABLE);
    if (window == nullptr)
    {
        std::cerr << "Window could not be created! SDL_Error: " << SDL_GetError() << std::endl;
        return 1;
    }

    renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr)
    {
        std::cerr << "Renderer could not be created! SDL_Error: " << SDL_GetError() << std::endl;
        return 1;
    }

    GenerateMap(0);

    SDL_SetWindowRelativeMouseMode(window, true);
    SDL_SetRenderTextureAddressMode(renderer, SDL_TEXTURE_ADDRESS_WRAP, SDL_TEXTURE_ADDRESS_WRAP);

    LoadTexture("quartz_block_side", 1);
    LoadTexture("diamond_block", 2);
    LoadTexture("redstone_block", 3);

    u64 then = SDL_GetPerformanceCounter();

    bool showMap = false;

    while (true)
    {
        u64 now = SDL_GetPerformanceCounter();
        f32 delta = ((f32)(now - then)) / SDL_GetPerformanceFrequency();
        then = now;

        SDL_GetWindowSize(window, &windowWidth, &windowHeight);

        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            switch (event.type)
            {
            case SDL_EVENT_QUIT:
                return 0;

            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE)
                {
                    return 0;
                }
                if (event.key.key == SDLK_G)
                {
                    GenerateMap(SDL_GetPerformanceCounter());
                }
                if (event.key.key == SDLK_TAB)
                {
                    showMap = !showMap;
                }
                keysDown.insert(event.key.key);
                break;
            case SDL_EVENT_KEY_UP:
                keysDown.erase(event.key.key);
                break;
            default:
                break;
            }
        }

        MovePlayer(delta);

        SDL_SetRenderDrawColor(renderer, 0xa2, 0xa2, 0xa2, 0xff);
        SDL_RenderClear(renderer);

        if (showMap)
        {
            DrawMap();
        }
        else
        {
            DrawView(playerPos, playerAngle);
        }

        SDL_RenderPresent(renderer);
    }
}