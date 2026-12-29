#include "CustomEffectManager.h"
#include "System/Graphic/Graphics.h"
#include "System/Shader/meshVFX/meshVFX.h"

#include <filesystem>


// 初期化
void CustomEffectManager::Initialize(ID3D11Device* device)
{
	// デバイスを保持する
	this->device = device;

}

// Jsonファイルの読み込み/キャッシュ
void CustomEffectManager::LoadEffectConfig(const std::string& effectName, const std::string& filePath)
{
	// 既に登録されていないかを確認する
	if (effectConfigs.find(effectName) == effectConfigs.end())
	{
		// 登録されていなければ一時的にeffectConfigを作る
		EffectConfig config;
		config.Load(filePath); // Jsonファイルを読み込む

		// 読み込みに成功したら設定を保存する
		effectConfigs[effectName] = config;

		// 読み込んだエフェクトのパスを覚えておく
		effectPaths[effectName] = filePath;
	}
}

// エフェクト再生
EffectHandle CustomEffectManager::PlayEffect(const std::string& effectName, DirectX::XMFLOAT3 position, DirectX::XMFLOAT3 angle, DirectX::XMFLOAT3 scale)
{
	auto it = effectConfigs.find(effectName);
	if (it == effectConfigs.end()) return InvalidEffect; // エフェクトが無かったら0を返す

	std::unique_ptr<CustomEffect> effect;
	auto& list = pool[effectName];

	// リストが空じゃなかったら
	if (!list.empty()) // 待機中が1個でもある時
	{
		effect = std::move(list.back()); // リストの最後の1個を取り出しeffectに移す
		list.pop_back();				 // 取り出した場所をリストから出す。
	}
	else // 0個(名前が初めて + 全部再生中)は新しく作る
	{
		effect = CreateEffect(effectName); // ないときだけ作る
		if (!effect) return InvalidEffect;
	}
	effect->Play(position, angle, scale);

	EffectHandle handle = nextHandle++;
	activeNames[handle] = effectName; // 保存場所を覚えておく
	activeEffects[handle] = std::move(effect);
	return handle;
}

// 常駐エフェクトを取得する(無ければつくる)
CustomEffect* CustomEffectManager::GetOrCreateResident(const std::string& effectName)
{
	// こののエフェクトがあるか探す
	auto it = residentEffects.find(effectName);
	if (it != residentEffects.end()) return it->second.get(); // 既にあったら見つけたのを返す

	// エフェクトを生成する
	auto effect = CreateEffect(effectName);
	if (!effect) return nullptr;

	effect->PlayResident();
	CustomEffect* ptr = effect.get();
	residentEffects[effectName] = std::move(effect); // 所有権を渡してそれを返す

	return ptr;
}

// 常駐エフェクトを使って指定位置に1回だけ発生させる
void CustomEffectManager::PlayBurst(const std::string& effectName, DirectX::XMFLOAT3 position, DirectX::XMFLOAT3 angle, DirectX::XMFLOAT3 scale)
{
	CustomEffect* effect = GetOrCreateResident(effectName);
	if (effect) effect->Burst(position, angle, scale);
}

// 更新処理
void CustomEffectManager::Update(float elapsedTime)
{
	// 終わったものをループしながら消す
	for (auto it = activeEffects.begin(); it != activeEffects.end();)
	{
		it->second->Update(elapsedTime);
		
		// 消す代わりにプールへ戻す
		if (it->second->IsFinished())
		{
			it->second->Stop(); // エフェクトは止めておく
			pool[activeNames[it->first]].push_back(std::move(it->second)); // 所有権を渡してエフェクトをプールに渡す
			activeNames.erase(it->first); // 再生が終わったものを消す
			it = activeEffects.erase(it); // 次の要素を消す
		}
		else
		{
			++it;
		}
	}

	// 常駐エフェクトの更新
	for (auto& [name, effect] : residentEffects)
	{
		effect->Update(elapsedTime);
	}
}

// 描画処理
void CustomEffectManager::Render(RenderContext& rc)
{
	// 全再生中のエフェクトを描画する
	for (auto& [handle, effect] : activeEffects)
	{
		effect->Render(rc);
	}

	for (auto& [name, effect] : residentEffects)
	{
		effect->Render(rc);
	}

}

// メッシュVFXの描画
void CustomEffectManager::RenderMeshVFX(ModelRenderer* modelRenderer)
{
	auto* shader = dynamic_cast<meshVFX*>(modelRenderer->GetShader(ShaderId::MeshVFX));

	if (!shader) return;

	ID3D11DeviceContext* dc = Graphics::Instance().GetDeviceContext();

	// モデル内の各メッシュを即時描画
	RenderContext rc;
	rc.deviceContext = dc;
	rc.renderState = Graphics::Instance().GetRenderState();
	rc.camera = &CameraManager::Instance().GetMainCamera(); // カメラ参照

	shader->Begin(rc);

	// 全再生中のメッシュVFXを描画する
	for (auto& [handle, effect] : activeEffects)
	{
		effect->RenderMeshVFX(shader, rc);
	}

	for (auto& [name, effect] : residentEffects)
	{
		effect->RenderMeshVFX(shader, rc);
	}

	shader->End(rc);
}

void CustomEffectManager::RenderDistortion(ModelRenderer* modelRenderer)
{
	auto* shader = dynamic_cast<meshVFX*>(modelRenderer->GetShader(ShaderId::MeshVFX));

	if (!shader) return;

	ID3D11DeviceContext* dc = Graphics::Instance().GetDeviceContext();

	// モデル内の各メッシュを即時描画
	RenderContext rc;
	rc.deviceContext = dc;
	rc.renderState = Graphics::Instance().GetRenderState();
	rc.camera = &CameraManager::Instance().GetMainCamera(); // カメラ参照

	shader->SetDistortionPass(true);
	shader->Begin(rc);

	// 全再生中のメッシュVFXを描画する
	for (auto& [handle, effect] : activeEffects)
	{
		effect->RenderDistortion(shader, rc);
	}
	for (auto& [name, effect] : residentEffects)
	{
		effect->RenderDistortion(shader, rc);
	}

	shader->End(rc);
	shader->SetDistortionPass(false);
}

// 全クリア
// 再生中のエフェクトだけ全部消す（読み込んだ設定は残す）
void CustomEffectManager::StopAll()
{
	activeNames.clear();
	activeEffects.clear();
}

void CustomEffectManager::Clear()
{
	pool.clear();
	activeNames.clear();
	activeEffects.clear();
	effectConfigs.clear();
	residentEffects.clear();
}

std::unique_ptr<CustomEffect> CustomEffectManager::CreateEffect(const std::string& effectName)
{
	// 名前を検索する
	auto it = effectConfigs.find(effectName);
	if (it == effectConfigs.end()) return nullptr;

	auto effect = std::make_unique<CustomEffect>();
	effect->Initialize(device, it->second);

	return effect;
}

void CustomEffectManager::CollectLights(LightManager& lightManager) const
{
	std::vector<PointLight> lights;
	for (const auto& [handle, effect] : activeEffects)   effect->CollectLights(lights);
	for (const auto& [name, effect] : residentEffects) effect->CollectLights(lights);

	for (const PointLight& l : lights) lightManager.AddFramePointLight(l);
}

// 再生中、または停止処理後に削除待ちのエフェクトが存在するかを確認する。
bool CustomEffectManager::Exists(EffectHandle handle) const
{
	return activeEffects.find(handle) != activeEffects.end();
}

void CustomEffectManager::Stop(EffectHandle handle)
{
	auto it = activeEffects.find(handle);
	if (it == activeEffects.end()) return; // 既に終わってたら何もしない
	it->second->Stop(); // CustomEffectのStopを呼ぶ
}

void CustomEffectManager::SetPosition(EffectHandle handle, const DirectX::XMFLOAT3& position)
{
	auto it = activeEffects.find(handle);
	if (it != activeEffects.end()) it->second->SetPosition(position);
}

void CustomEffectManager::SetAngle(EffectHandle handle, const DirectX::XMFLOAT3& angle)
{
	auto it = activeEffects.find(handle);
	if (it != activeEffects.end()) it->second->SetAngle(angle);
}

void CustomEffectManager::SetScale(EffectHandle handle, const DirectX::XMFLOAT3& scale)
{
	auto it = activeEffects.find(handle);
	if (it != activeEffects.end()) it->second->SetScale(scale);
}

// 編集したエフェクトを反映する
void CustomEffectManager::ReloadByPath(const std::string& savePath)
{
	std::error_code error;
	for (auto& reload : effectPaths)
	{
		// 一致したパスがあるか
		// equivalent：同じファイルを指しているかを調べる関数
		if (std::filesystem::equivalent(reload.second.c_str(), savePath.c_str(), error))
		{
			effectConfigs.erase(reload.first);   // 登録済みのエフェクトを消す
			pool.erase(reload.first);			 // 待機中のエフェクトを消す
			residentEffects.erase(reload.first); // 常駐エフェクトを消す

			// 再生中のエフェクトを消す
			for (auto it = activeEffects.begin(); it != activeEffects.end();)
			{
				// 対象のハンドルから名前をもらう
				std::string targetName = activeNames[it->first];

				// 同じKeyの名前があったら
				if (reload.first == targetName)
				{
					activeNames.erase(it->first);
					it = activeEffects.erase(it); // eraseは次の要素を返す
				}
				else 
				{
					// 見つからなかったら次へ進む
					++it; 
				}
			}

			// エフェクトを再度読み込む
			LoadEffectConfig(reload.first, reload.second);
		}
	}
}

// 削除時にフェードアウトする
void CustomEffectManager::DeathTriggerFade(EffectHandle handle)
{
	auto it = activeEffects.find(handle);
	if (it != activeEffects.end()) it->second->DeathTriggerFade();
}

void CustomEffectManager::AvoidTriggerFade(EffectHandle handle)
{
	auto it = activeEffects.find(handle);
	if (it != activeEffects.end()) it->second->AvoidTriggerFade();
}

// 事前にエフェクトを読み込んでおく
void CustomEffectManager::Prewarm(const std::string& effectName, int count)
{
	auto& list = pool[effectName]; // キーを登録する

	while ((int)list.size() < count) // 指定した値まで回す
	{
		auto effect = CreateEffect(effectName); // エフェクトを作る
		if (!effect) return;
		list.push_back(std::move(effect)); // 所有権を渡して積み込む
	}
}

