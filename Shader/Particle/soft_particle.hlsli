Texture2D scene_depth : register(t10);

cbuffer SOFT_PARTICLE_CONSTANT_BUFFER : register(b3)
{
    float projA;
    float projB;
    float softDistance;
    float pad;
};

// 深度(0～1)→カメラからの距離
float LinearDepth(float depth)
{
    // ニアとファーからその間の物体の深度と計算して距離を出す
    return projB / (depth - projA);
}

// 壁に近いほど0,離れるほど１
float SoftFade(float4 position)
{
    // position.xy：今書いているピクセルの画面上の位置(例：（960.0, 540.5）)
    // int3(position.xy, 0)：整数にして(960, 540, 0)にする。最後の０ミップレベルで０は元の大きさ
    // scene_depth.Load：深度テクスチャの横：960・縦：540の値を読む
    // .r：深度は1つの数字だけなので、rを取り出す
    float scene = LinearDepth(scene_depth.Load(int3(position.xy, 0)).r);
    float self = LinearDepth(position.z);
    return saturate((scene - self) / max(softDistance, 0.001f));
}