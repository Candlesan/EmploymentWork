#include "noise.hlsli"

cbuffer FOG_CONSTANT_BUFFER : register(b2)
{
    row_major float4x4 inverse_view_projection;
    float4 camera_position;
    float4 fog_color;
    float fog_density;
    float fog_height;
    float fog_height_falloff;
    float start_distance;
    float fog_cutoff_distance;
    float time;
    float time_scale;
    float seed_scale;
};

// カメラからその物まで、霧の中をどれだけ通ったかを計算する関数
// 遠くの物ほど、たくさん霧の中を通る = 濃い
// 低い場所ほど霧が濃いので、低い所を通るほど濃い
float fog_density_distribution(float3 d, float3 o, float b, float c )
{
    // Crytek（ゲーム会社）の論文の公式
    // 距離と高さを入れると霧の濃さ(0～1)で返ってくる
    float f = 0;
    f = b * exp(-c * o.y) * length(d) * (1.0 - exp(-c * d.y)) / (c * d.y);
    return max(0.0, 1.0 - exp(-f));
}

float3 CulcFog(float3 color, float2 uv, float depth)
{
    // 画面の位置と深度からワールド座標に変換する
    float4 position;
    position.x = uv.x * +2 - 1;
    position.y = uv.y * -2 + 1;
    position.z = depth;
    position.w = 1;

    position = mul(position, inverse_view_projection);
    position = position / position.w;

    float3 v = position.xyz; // 物の位置
    float3 o = camera_position.xyz; // カメラの位置
    
    o.y -= fog_height;

    float3 d = v - o; // カメラから物へのベクトル
    const float b = fog_density;
    const float c = fog_height_falloff;    
    float f = fog_density_distribution(d, o, b, c); // 霧の濃さ
    
    float k = c * d.y;
    float h = (abs(k) > 0.0001f) ? (1.0f - exp(-k)) / k : 1.0f;
    f = b * exp(-c * o.y) * length(d) * h;

#if 1
    const float distance = length(d);

    f *= exp(-0.1 * max(0.0, start_distance - distance)); // 近くの霧は薄く

    f *= exp(-0.1 * max(0.0, distance - fog_cutoff_distance)); // 遠すぎる物(空など)は霧を掛けない
#endif

    float3 fog = fog_color.rgb;
    float fog_intensity = fog_color.w;

#if 1
    float t = time * time_scale;
    float3 p = position.xyz * seed_scale;
    fog *= fbm(p + normalize(float3(1.0, 0.0, 0.5)) * t); // 霧の色にノイズを掛ける
    fog *= fog_intensity;
#endif

    return lerp(color, fog, f);
}
