#pragma once
#include "System/UI/EffectEditor/EffectManager/CustomEffectManager.h"

#include "GamePlay/Object/Magic/MagicManager.h"
#include "GamePlay/Object/Magic/MagicInfor.h"
#include "GamePlay/Object/Magic/MagicMove/HommingMagic/HomingMove.h"

#include <fstream>
#include <random>


class Stardust
{
public:
	struct StardustConfig : public MagicInfo
	{
		float starSpace = 1.0f; // 星同士の間隔
		float starSpawnInterval = 0.1f; // 星々の生成間隔
		float spreadStrength = 1.0f; // 撃ち出す時に外へ散らす強さ（0でまっすぐ）
		HomingMove::HomingMoveContext homing;

		void Save() const
		{
			nlohmann::json j;
			SaveBase(j); // 親(共通部分)を保存

			j["starSpace"] = starSpace;
			j["starSpawnInterval"] = starSpawnInterval;
			j["spreadStrength"] = spreadStrength;
			j["homingDulation"] = homing.homingDulation;
			j["homingRadius"] = homing.homingRadius;
			j["turnSpeed"] = DirectX::XMConvertToDegrees(homing.turnSpeed);

			std::ofstream file("Data/Json/Magic/Stardust.json");
			file << j.dump(4);
		}

		void Load()
		{
			std::ifstream file("Data/Json/Magic/Stardust.json");

			if (file.is_open())
			{
				nlohmann::json j;
				file >> j;

				LoadBase(j); // 親を読み込む
				if (j.find("starSpace") != j.end()) starSpace = j["starSpace"];
				if (j.find("starSpawnInterval") != j.end()) starSpawnInterval = j["starSpawnInterval"];
				if (j.find("spreadStrength") != j.end()) spreadStrength = j["spreadStrength"];
				if (j.find("homingDulation") != j.end()) homing.homingDulation = j["homingDulation"];
				if (j.find("homingRadius") != j.end()) homing.homingRadius = j["homingRadius"];
				if (j.find("turnSpeed") != j.end()) homing.turnSpeed = DirectX::XMConvertToRadians(j["turnSpeed"]);;
			}
		}
	};

private:
	enum class StarStage
	{
		Create, // 生成中
		Shot	// 発射
	};

public:
	// 初期化
	void Initialize();

	// 発射関数
	void Emit(MagicManager* manager, const MagicSpawnInfo& info, const StardustConfig& config);

	// 更新処理
	void Update(float elapsedTime, MagicManager* manager, const MagicSpawnInfo& info, const StardustConfig& config, bool isTriggered);

	// GUI描画
	void DrawGUI(StardustConfig& config);

private:
	// スポーン位置を計算する関数
	// Pos：星の位置
	DirectX::XMFLOAT3 CalcSpawnPosition(DirectX::XMFLOAT3 localPos, const MagicSpawnInfo& info, const StardustConfig& config) const;

private:
	std::vector<EffectHandle> starHandles; // 背中に置いてある星のエフェクトのハンドル

	// 仮の星の位置
	std::vector<DirectX::XMFLOAT3> starPos = {
		{  1.79f,  1.78f, 0.0f }, // 0 頭の先
		{  1.21f,  2.01f, 0.0f }, // 1
		{  0.62f,  1.13f, 0.0f }, // 2
		{  0.84f,  0.48f, 0.0f }, // 3 首
		{ -1.10f, -0.42f, 0.0f }, // 4 背中
		{ -1.95f, -2.01f, 0.0f }, // 5 しっぽ
		{ -0.68f, -1.32f, 0.0f }, // 6 おなか
		{  1.62f,  0.27f, 0.0f }, // 7 胸
		{  1.95f, -0.50f, 0.0f }, // 8 ✦ 一番大きい星
	};

	StarStage stage = StarStage::Create;

	int shotStarNum = 0;					  // 何番目の星を撃つか
	int createdStar = 0;					  // 生成した数
	float shotTimer = 0.0f;					  // 次を撃つまでのの残り時間
};