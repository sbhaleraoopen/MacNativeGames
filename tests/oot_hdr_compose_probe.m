/* Ocarina of Time's HDR scene mapping (totk_hdr_compose.h, oot_hdr_scene_msl), run on the GPU over a drawn picture: which
   points count as lights (oot_light) and what the mapping makes of them. No game shader is needed for that. argv[1]
   (optional): the compose MSL 99d1ecbf from the player's shader seed; its twin must differ from it only by what HDR adds. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#define TOTK_HDR_FRONTEND 1   /* the parameters' initial values, no frontend */
#define GAME_OOT 1
#include "../games/totk/third_party/d2r_gfx/gfx/nvn/totk_hdr.h"
#include "../games/totk/third_party/d2r_gfx/gfx/nvn/totk_hdr_compose.h"

static int failures;
static void check(int ok, const char *what) { printf("%s: %s\n", ok ? "pass" : "FAIL", what); if (!ok) failures++; }

enum { W = 2560, H = 1440 };
static float *picture;
static void disc(int cx, int cy, float radius, float r, float g, float b) {
    for (int y = MAX(0, (int)(cy - radius)); y <= MIN(H - 1, (int)(cy + radius)); y++)
        for (int x = MAX(0, (int)(cx - radius)); x <= MIN(W - 1, (int)(cx + radius)); x++)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= radius * radius) {
                float *p = picture + 4 * (y * W + x); p[0] = r; p[1] = g; p[2] = b; p[3] = 1;
            }
}
static float brightest(const float *c) { return fmaxf(c[0], fmaxf(c[1], c[2])); }

int main(int argc, char **argv) {
    @autoreleasepool {
        NSString *msl = oot_hdr_scene_msl();
        check(msl != nil, "the shared scene mapping still has the anchors Ocarina of Time's edit needs");
        if (!msl) return 1;
        if (argc > 1) {
            NSString *source = [NSString stringWithContentsOfFile:@(argv[1]) encoding:NSUTF8StringEncoding error:nil], *twin = hdr_twin_source(1, source);
            check(twin != nil, "the compose 99d1ecbf has the HDR twin's anchors");
            NSString *back = [twin stringByReplacingOccurrencesOfString:msl withString:@""];
            back = [back stringByReplacingOccurrencesOfString:@"\nstruct TotkHDRUniform { float4 display; float4 tone; float4 color; float4 art; };\n" withString:@""];
            back = [back stringByReplacingOccurrencesOfString:@", constant TotkHDRUniform& hdrConfig [[buffer(30)]]" withString:@""];
            NSRange from = [back rangeOfString:@"    if (hdrConfig.display.x > 0.5) {\n"], to = [back rangeOfString:@"    out.m_34.w = _80;"];
            if (twin && from.length && to.location > from.location) back = [back stringByReplacingCharactersInRange:NSMakeRange(from.location, to.location - from.location) withString:@""];
            NSCharacterSet *space = NSCharacterSet.whitespaceAndNewlineCharacterSet;
            NSString *(^packed)(NSString *) = ^(NSString *t) { return [[t componentsSeparatedByCharactersInSet:space] componentsJoinedByString:@""]; };
            check(twin && [packed(back) isEqualToString:packed(source)], "with HDR off the twin is the game's own shader");
        }
        TotkHDRUniform u; totk_hdr_uniform_snapshot(&u, 8, 1);
        /* the scene, in the values the compose reads (identity colour matrix, exposure 1) */
        picture = calloc((size_t)W * H * 4, sizeof(float));
        for (int i = 0; i < W * H; i++) { float *p = picture + 4 * i; int sky = i / W < H / 2; p[0] = sky ? 0.03f : 0.12f; p[1] = sky ? 0.1f : 0.13f; p[2] = sky ? 0.22f : 0.18f; p[3] = 1; }
        disc(400, 200, 1.5f, 0.35f, 0.4f, 0.5f);     /* a star */
        disc(1000, 300, 150, 0.3f, 0.34f, 0.4f);     /* a cloud */
        disc(1900, 300, 45, 1.4f, 1.3f, 1.2f);       /* Navi, a flame */
        disc(400, 1100, 1.5f, 0.3f, 0.32f, 0.4f);    /* a grain of stone */
        disc(1900, 1100, 1.5f, 1.4f, 1.3f, 1.0f);    /* a far lamp */
        enum { STAR, CLOUD, FLAME, GRAIN, LAMP, SKY, FLOOR, POINTS };
        const float at[POINTS][2] = {{400, 200}, {1000, 300}, {1900, 300}, {400, 1100}, {1900, 1100}, {1400, 600}, {1000, 1000}};
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice(); NSError *e = nil;
        NSString *kernel = [NSString stringWithFormat:@"#include <metal_stdlib>\nusing namespace metal;\n%@\n"
            "struct U { float4 display; float4 tone; float4 color; float4 art; };\n"
            "kernel void k(texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]], constant U& u [[buffer(0)]], constant float2* at [[buffer(1)]],\n"
            "              constant float4* c [[buffer(2)]], device float4* o [[buffer(3)]], uint i [[thread_position_in_grid]]) {\n"
            "    float2 uv = (at[i] + 0.5) / float2(%d, %d); float3 raw = t.sample(s, uv, level(0)).rgb; float2 light = oot_light(t, s, uv, c);\n"
            "    o[i * 3] = float4(clamp(oot_curve(raw), 0.0, 1.0), 0); o[i * 3 + 1] = float4(hdr_scene_map(raw, light, u.display.y, u.tone, u.color, u.art), 0); o[i * 3 + 2] = float4(light, 0, 0);\n"
            "}\n"
            "kernel void ramp(constant U& u [[buffer(0)]], device float* o [[buffer(3)]], uint i [[thread_position_in_grid]]) {\n"
            "    o[i] = hdr_scene_map(float3(float(i) * 0.02), float2(0), u.display.y, u.tone, u.color, u.art).g;\n"
            "}\n", msl, W, H];
        id<MTLLibrary> lib = [dev newLibraryWithSource:kernel options:nil error:&e];
        if (!lib) { printf("FAIL: the mapping does not compile: %s\n", e.localizedDescription.UTF8String); return 1; }
        MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA32Float width:W height:H mipmapped:NO];
        id<MTLTexture> t = [dev newTextureWithDescriptor:d];
        [t replaceRegion:MTLRegionMake2D(0, 0, W, H) mipmapLevel:0 withBytes:picture bytesPerRow:W * 16];
        const float matrix[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 1, 1, 0}};   /* c3: three rows, then the exposure in z */
        id<MTLBuffer> out = [dev newBufferWithLength:POINTS * 48 options:MTLResourceStorageModeShared], line = [dev newBufferWithLength:400 * 4 options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> cb = [[dev newCommandQueue] commandBuffer]; id<MTLComputeCommandEncoder> en = [cb computeCommandEncoder];
        id<MTLComputePipelineState> points = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"k"] error:&e], ramp = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"ramp"] error:&e];
        [en setTexture:t atIndex:0]; [en setSamplerState:[dev newSamplerStateWithDescriptor:[MTLSamplerDescriptor new]] atIndex:0];
        [en setBytes:&u length:sizeof u atIndex:0]; [en setBytes:at length:sizeof at atIndex:1]; [en setBytes:matrix length:sizeof matrix atIndex:2];
        [en setBuffer:out offset:0 atIndex:3]; [en setComputePipelineState:points]; [en dispatchThreads:MTLSizeMake(POINTS, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
        [en setBuffer:line offset:0 atIndex:3]; [en setComputePipelineState:ramp]; [en dispatchThreads:MTLSizeMake(400, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
        [en endEncoding]; [cb commit]; [cb waitUntilCompleted];
        const float *o = out.contents, *r = line.contents;
#define SDR(p) brightest(o + 12 * (p))
#define HDR(p) brightest(o + 12 * (p) + 4)
#define LIGHT(p) fmaxf(o[12 * (p) + 8], o[12 * (p) + 9])
        for (int p = 0; p < POINTS; p++) printf("  point %d: SDR %.3f HDR %.3f light %.2f\n", p, SDR(p), HDR(p), LIGHT(p));
        check(HDR(STAR) > 1.5f, "a star on a blue night sky goes above white");
        check(HDR(FLAME) > 3 && HDR(LAMP) > 3, "a flame and a far lamp go far above white");
        check(LIGHT(CLOUD) == 0 && LIGHT(GRAIN) == 0 && LIGHT(SKY) == 0 && LIGHT(FLOOR) == 0, "a cloud, a grain of stone, the sky and the floor are no lights");
        check(fabsf(HDR(CLOUD) / SDR(CLOUD) - 1) < 0.05f && fabsf(HDR(SKY) / SDR(SKY) - 1) < 0.05f && fabsf(HDR(FLOOR) / SDR(FLOOR) - 1) < 0.05f, "and keep the brightness SDR gives them");
        int rising = 1; for (int i = 1; i < 400; i++) rising &= r[i] >= r[i - 1];
        check(rising && r[399] <= 8.01f, "brighter in is never darker out, and nothing passes the display's peak");
        if (!failures) printf("pass: Ocarina of Time HDR compose\n");
        return failures != 0;
    }
}
