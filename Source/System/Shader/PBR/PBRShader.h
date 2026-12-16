#pragma once
#include "System/Shader/Shader.h"

class PBRShader : public Shader
{
public:
    PBRShader(ID3D11Device* device);
    ~PBRShader() override = default;

    // 開始処理
    void Begin(const RenderContext& rc) override;

    // 更新処理
    void Update(const RenderContext& rc, const Model::Mesh& mesh) override;

    // 終了処理
    void End(const RenderContext& rc) override;

private:
    struct CbMesh
    {
        DirectX::XMFLOAT4 materialColor; 

        DirectX::XMFLOAT3 emissiveColor; 
        float pad0;                      

        DirectX::XMFLOAT4 ambientColor;  

        float metalness;                 
        float roughness;                 
        float adjustMetalness;           
        float adjustRoughness;           

        float oclusionStrength;          
        float alphaCutoff;               
        int hasBaseColorTexture;         
        int hasEmissiveTexture;          

        int hasMetalnessRoughnessTexture;
        int hasOcclusionTexture;         
        int hasNormalTexture;            
        float dissolve;

        DirectX::XMFLOAT4 rimLight;
    };
    Microsoft::WRL::ComPtr<ID3D11VertexShader>        vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader>        pixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout>        inputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer>            meshConstantBuffer;

    // シャドウマップ
    struct shadowmap_constants
    {
        DirectX::XMFLOAT4X4    stage_light_view_projection;
        DirectX::XMFLOAT4X4    character_light_view_projection;
        DirectX::XMFLOAT4     shadow_color;
        float                stage_shadow_attenuation;
        float                stage_shadow_bias;
        float                character_shadow_attenuation;
        float                character_shadow_bias;
    };
    Microsoft::WRL::ComPtr<ID3D11Buffer> shadowmap_constant_buffer;

    // シャドウマップ関係
    Microsoft::WRL::ComPtr<ID3D11Buffer> shadowmap_scene_constant_buffer;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> shadowmap_depth_stencil_view;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadowmap_shader_resource_view;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> shadowmap_sampler_state;

    // IBL用のテクスチャ
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> diffuse_iem_shader_resource_view;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> specular_pmrem_shader_resource_view;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> lut_ggx_shader_resource_view;
};