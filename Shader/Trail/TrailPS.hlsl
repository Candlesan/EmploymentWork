#include "Trail.hlsli"
#include "../Common/shading_functions.hlsli" 

Texture2D spriteTexture : register(t0);
SamplerState spriteSampler : register(s0);

// ピクセルシェーダーエントリポイント
float4 main(VS_OUT pin) : SV_TARGET
{
    float4 texColor = spriteTexture.Sample(spriteSampler, pin.texcoord);
    texColor.rgb = pow(texColor.rgb, GammaFactor);
    
    return texColor * pin.color;
}
