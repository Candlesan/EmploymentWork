#include "PBRShader.hlsli"

// テクスチャ
Texture2D baseColorTexture : register(t0);
Texture2D emissiveTexture : register(t1);
Texture2D metalnessRoughnessTexture : register(t2);
Texture2D occlusionTexture : register(t3);
Texture2D normalTexture : register(t4);

// サンプラー
SamplerState samplerLinear : register(s0);
SamplerState sampler_anistoropic : register(s1);

// IBL用テクスチャ
TextureCube diffuse_iem : register(t33);
TextureCube specular_pmrem : register(t34);
Texture2D lut_ggx : register(t35);

// シャドウマップ
Texture2D stage_shadow_map : register(t5);
Texture2D character_shadow_map : register(t6);
SamplerComparisonState shadow_sampler_state : register(s5);

// 影をぼかす処理
float SampleShadowPCF(Texture2D map, float3 tc, float bias)
{
    float2 size;
    map.GetDimensions(size.x, size.y);
    float2 texel = 1.0f / size;
    float depth = tc.z - bias;
    
    float lit = 0.0f;
    [unroll]for (int y = -1; y <= 1; ++y)
    [unroll]for (int x = -1; x <= 1; ++x)
            lit += map.SampleCmpLevelZero(shadow_sampler_state, tc.xy + float2(x, y) * texel, depth);
    
    return lit / 9.0f;
}

// ディゾルブ処理
float Hash(float3 p)
{
    // ワールド座標からデタラメな数を1つ作る
    p = frac(p * 0.3183099f + 0.1f); // 適当な数を描けて、少数部分だけを残す
    p *= 17.0f; // 値を大きくして散らす
    return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); // xyzを混ぜて０～１で返す
}
float ValueNoise(float3 p)
{
    // 区間を1×1×１に区切って考える
    float3 i = floor(p), f = frac(p); // i;どの場所にいるか（整数） f:そのマスの中のどこにいるか（０～１）
    f = f * f * (3.0f - 2.0f * f); // 折れないように滑らかにする
    
    // マスの角が8つ合ってHashを取る。
    // 8つの値をfの割合でx → y → z の順に混ぜる（3次元の線形補間）
    return lerp(lerp(lerp(Hash(i + float3(0, 0, 0)), Hash(i + float3(1, 0, 0)), f.x),
                     lerp(Hash(i + float3(0, 1, 0)), Hash(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(Hash(i + float3(0, 0, 1)), Hash(i + float3(1, 0, 1)), f.x),
                     lerp(Hash(i + float3(0, 1, 1)), Hash(i + float3(1, 1, 1)), f.x), f.y), f.z);
}

float4 main(VS_OUT pin, bool is_front_face : SV_IsFrontFace) : SV_TARGET
{
    // ベースカラーを取得
    float4 base_color = materialColor;
    
    float noise = 0.0f;
    if (dissolve > 0.0f)
    {
        noise = ValueNoise(pin.w_position.xyz * 8.0f); // 8.0を変えると模様が変わる
        clip(noise - dissolve); // clipで削る（描画しない）
    }
    
    if (hasBaseColorTexture > 0)
    {
        float4 tex_color = baseColorTexture.Sample(samplerLinear, pin.texcoord);
        tex_color.rgb = pow(tex_color.rgb, GammaFactor);
        base_color *= tex_color;
        clip(base_color.a - alphaCutoff);
    }
    
    // 自己発光色を取得
    float3 emisive_color = emissiveColor;
    if (hasEmissiveTexture > 0)
    {
        float3 emissive_tex = emissiveTexture.Sample(samplerLinear, pin.texcoord).rgb;
        emissive_tex = pow(emissive_tex, GammaFactor);
        emisive_color *= emissive_tex;
    }

    // 法線/従法線/接線の計算
    float3 N = normalize(pin.w_normal.xyz);
    float3 T = normalize(pin.w_tangent.xyz);
    float sigma = pin.w_tangent.w;
    T = normalize(T - N * dot(N, T));
    float3 B = normalize(cross(N, T) * sigma);
    
    // 裏面描画の場合は反転
    if (is_front_face == false)
    {
        T = -T;
        B = -B;
        N = -N;
    }

    // 法線マッピング
    if (hasNormalTexture > 0)
    {
        float3 normal_map = normalTexture.Sample(samplerLinear, pin.texcoord);
        normal_map = (normal_map * 2.0f) - 1.0f;
        normal_map = normalize(normal_map * float3(1.0f, 1.0f, 1.0f));
        N = normalize((normal_map.x * T) + (normal_map.y * B) + (normal_map.z * N));
    }

    // 金属質/粗さを取得
    float final_roughness = roughness;
    float final_metalness = metalness;
    if (hasMetalnessRoughnessTexture > 0)
    {
        float4 sampled = metalnessRoughnessTexture.Sample(samplerLinear, pin.texcoord);
        final_roughness *= sampled.g;
        final_metalness *= sampled.b;
    }

#if 1
    final_roughness = clamp(final_roughness + adjustroughness, 0.0001f, 1.0f);
    final_metalness = clamp(final_metalness + adjustmetalness, 0.0001f, 1.0f);
#endif

    // 光の遮蔽値を取得
    float occlusion_factor = 1.0f;
    if (hasOcclusionTexture > 0)
    {
        occlusion_factor = occlusionTexture.Sample(samplerLinear, pin.texcoord).r;
    }
    const float occlusion_strength = occlusionStrength;
    
    // (非金属部分)
    float4 albedo = base_color;
    
    // 入射光のうち拡散反射になる割合
    float3 diffuse_reflectance = lerp(albedo.rgb, 0.0f, final_metalness);
    
    // 垂直反射時のフレネル反射率
    float3 F0 = lerp(0.04f, albedo.rgb, final_metalness);
    
    // 視線ベクトル
    float3 V = normalize(pin.w_position.xyz - cameraPosition.xyz);

    // 直接光のシェーディング
    float3 total_diffuse = 0, total_specular = 0;
    {
        // 平行光源の処理
        {
            float3 diffuse = (float3) 0, specular = (float3) 0;
            float3 L = normalize(lightDirection.xyz);
            float3 LC = lightColor.rgb;
            DirectBRDF(diffuse_reflectance, F0, N, V, L, LC, final_roughness, diffuse, specular);

            float stage_lit = SampleShadowPCF(stage_shadow_map, pin.stage_shadow_texcoord, stage_shadow_bias);
            float chara_lit = SampleShadowPCF(character_shadow_map, pin.character_shadow_texcoord, character_shadow_bias);
            
            float stage_atten = lerp(1.0f, stage_shadow_attenuation, 1.0f - stage_lit);
            float chara_atten = lerp(1.0f, character_shadow_attenuation, 1.0f - chara_lit);
            float atten = min(stage_atten, chara_atten); // 暗いほうを使う
            
            diffuse *= atten;
            specular *= atten;
            total_diffuse += diffuse;
            total_specular += specular;
        }
        
        // 点光源の処理
        [loop] // 意味：ループを展開しないで、本当にループとしてコンパイルしてという指示
        for (int i = 0; i < pointLightCount; ++i)
        {
            float3 toPixel = pin.w_position.xyz - pointLights[i].position.xyz; // ライト→ピクセル
            float dist = length(toPixel);
            float range = pointLights[i].position.w;
            if (dist >= range) continue; // 範囲外は計算しない
            
            float3 L = toPixel / max(dist, 0.0001f); // 0除算よけ
            if (dot(N, -L) <= 0.0f) continue; // 裏側から当たる光は無視する

            float atten = CalcDistanceAttenuation(dist, range);
            
            float3 diffuse = 0, specular = 0;
            DirectBRDF(diffuse_reflectance, F0, N, V, L, pointLights[i].color.rgb, final_roughness, diffuse, specular);
            total_diffuse += diffuse * atten;
            total_specular += specular * atten;
        }
        
        // スポットライトの処理
        [loop]
        for (int j = 0; j < spotLightCount; ++j)
        {
            float3 toPixel = pin.w_position.xyz - spotLights[j].position.xyz; // ライト→ピクセル
            float dist = length(toPixel);
            float range = spotLights[j].position.w;
            if (dist >= range) continue; // 範囲外は計算しない
                
            float3 L = toPixel / max(dist, 0.0001f); // 0除算よけ
            if (dot(N, -L) <= 0.0f) continue; // 裏側から当たる光は無視する
               
            float spot = CalcSpotAttenuation(L, spotLights[j].direction.xyz,
                                            spotLights[j].cone.x, spotLights[j].cone.y);
            if (spot <= 0.0f) continue; // コーンの外
            
            float atten = CalcDistanceAttenuation(dist, range) * spot;
            
            float3 diffuse = 0, specular = 0;
            DirectBRDF(diffuse_reflectance, F0, N, V, L, spotLights[j].color.rgb, final_roughness, diffuse, specular);
            total_diffuse += diffuse * atten;
            total_specular += specular * atten;
        }
    }
    
    // IBL処理
    float3 ambient = ambient_color.rgb * ambient_color.a;
    total_diffuse += ambient * DiffuseIBL(N, V, final_roughness, diffuse_reflectance, F0, diffuse_iem, samplerLinear);
    total_specular += ambient * SpecularIBL(N, V, final_roughness, F0, lut_ggx, specular_pmrem, samplerLinear);

    // 遮蔽処理
    total_diffuse = lerp(total_diffuse, total_diffuse * occlusion_factor, occlusionStrength);
    total_specular = lerp(total_specular, total_specular * occlusion_factor, occlusionStrength);
      
    // 色生成
    float3 color = total_diffuse + total_specular + emisive_color;
    
    // sRGB空間へ
    
    if (dissolve > 0.0f)
    {
                          //↓値を０から１に収める
        float edge = 1.0f - saturate((noise - dissolve) / 0.05f); // ふちを光らせる
        color += float3(1.0f, 1.0f, 1.0f) * edge * 4.0f; // 強めにするとブルームで光る
    }
    
    if (rimLight.w > 0.0f)
    {
        color += CharacterRimLight(N, V, rimLight.rgb, rimLight.w);
    }
    
    return float4(color, base_color.a);
}