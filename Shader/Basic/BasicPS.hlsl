#include "Basic.hlsli"
#include "../Common/shading_functions.hlsli" 

cbuffer CbMesh : register(b0)
{
	float4		materialColor;
};

Texture2D DiffuseMap		: register(t0);
SamplerState LinearSampler	: register(s0);

float4 main(VS_OUT pin) : SV_TARGET
{
    float4 tex = DiffuseMap.Sample(LinearSampler, pin.texcoord);
    tex.rgb = pow(tex.rgb, GammaFactor);
    tex *= materialColor;
    
    return tex;
}
