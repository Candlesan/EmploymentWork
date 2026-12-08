#pragma once
#include "GamePlay/Object/Magic/MagicManager.h"
#include "GamePlay/Object/Magic/MagicInfor.h"
#include <fstream>
#include <random>


class InterceptMagic
{
public:
	struct InterceptMagicConfig : public MagicInfo
	{
		float interceptRadius = 50.0f; // 迎撃の範囲
		bool useShake = false;

		float maxDrain = 3.0f;		// 最大の吸収量
		float minDrain = 0.0f;		// 最小の吸収量
		float drainDecay = 0.3f;	// 1発撃つごとに減る吸収量
		float drainRegene = 1.0f;	// 離したときに1秒当たり戻る量

		DirectX::XMFLOAT3 spawnOffsets[6] = {
			{ -1.0f,  1.0f,   0.0f }, // 左上
			{ -2.0f,  0.5f,   0.0f }, // 左中
			{ -1.0f,  0.25f,  0.0f }, // 左下
			{  1.0f,  1.0f,   0.0f }, // 右上
			{  2.0f,  0.5f,   0.0f }, // 右中
			{  1.0f,  0.25f,  0.0f }  // 右下    
		};

		DirectX::XMFLOAT3 offsetPosition = { 0.0f, 0.0f, 0.0f }; // 発生位置のズレ
		DirectX::XMFLOAT3 offsetAngle = { 0.0f, 0.0f, 0.0f };    // 回転のズレ
		DirectX::XMFLOAT3 offsetScale = { 1.0f, 1.0f, 1.0f };    // スケール倍率

		void Save() const
		{
			nlohmann::json j;
			SaveBase(j); // 親(共通部分)を保存

			j["interceptRadius"] = interceptRadius;
			j["maxDrain"] = maxDrain;
			j["minDrain"] = minDrain;
			j["drainDecay"] = drainDecay;
			j["drainRegene"] = drainRegene;
			j["offsetPosition"] = { offsetPosition.x, offsetPosition.y, offsetPosition.z };
			j["offsetAngle"] = { offsetAngle.x, offsetAngle.y, offsetAngle.z };
			j["offsetScale"] = { offsetScale.x, offsetScale.y, offsetScale.z };
			j["spawnOffsets"] = {
				{ spawnOffsets[0].x, spawnOffsets[0].y, spawnOffsets[0].z },
				{ spawnOffsets[1].x, spawnOffsets[1].y, spawnOffsets[1].z },
				{ spawnOffsets[2].x, spawnOffsets[2].y, spawnOffsets[2].z },
				{ spawnOffsets[3].x, spawnOffsets[3].y, spawnOffsets[3].z },
				{ spawnOffsets[4].x, spawnOffsets[4].y, spawnOffsets[4].z },
				{ spawnOffsets[5].x, spawnOffsets[5].y, spawnOffsets[5].z }
			};

			std::ofstream file("Data/Json/Magic/InterceptMagic.json");
			file << j.dump(4);
		}

		void Load()
		{
			std::ifstream file("Data/Json/Magic/InterceptMagic.json");

			if (file.is_open())
			{
				nlohmann::json j;
				file >> j;

				LoadBase(j); // 親を読み込む
				if (j.find("interceptRadius") != j.end()) interceptRadius = j["interceptRadius"];
				if (j.find("maxDrain") != j.end()) maxDrain = j["maxDrain"];
				if (j.find("minDrain") != j.end()) minDrain = j["minDrain"];
				if (j.find("drainDecay") != j.end()) drainDecay = j["drainDecay"];
				if (j.find("drainRegene") != j.end()) drainRegene = j["drainRegene"];
				if (j.find("offsetPosition") != j.end()) offsetPosition = { j["offsetPosition"][0], j["offsetPosition"][1], j["offsetPosition"][2] };
				if (j.find("offsetAngle") != j.end()) offsetAngle = { j["offsetAngle"][0], j["offsetAngle"][1], j["offsetAngle"][2] };
				if (j.find("offsetScale") != j.end()) offsetScale = { j["offsetScale"][0], j["offsetScale"][1], j["offsetScale"][2] };
				if (j.find("spawnOffsets") != j.end()) {
					for (int i = 0; i < 6; ++i) {
						spawnOffsets[i] = {
							j["spawnOffsets"][i][0],
							j["spawnOffsets"][i][1],
							j["spawnOffsets"][i][2]
						};
					}
				}
			}
		}
	};

public:
	// 初期化
	void Initialize();

	// 発射関数
	void Emit(MagicManager* manager, const MagicSpawnInfo& info, const InterceptMagicConfig& config, MagicBase* target, float drain);

	// 更新処理
	bool Update(
		float elapsedTime,
		MagicManager* manager, const MagicSpawnInfo& info, const InterceptMagicConfig& config,
		bool isTriggered, MagicBase* target, float drain);

	// GUI描画
	void DrawGUI(InterceptMagicConfig& config);

	// エフェクト用のセッター
	void SetEffect(const std::string& effectName) { interceptMagic = effectName; }
	void SetHitEffect(const std::string& hitEffectName) { interceptHitEfc = hitEffectName; }

private:
	std::string interceptMagic = "InterceptShot"; // エフェクト本体
	std::string interceptHitEfc = "Intercept"; // ヒットエフェクト

	int currentSpawnIndex = 0;
	float rapidTimer = 0.0f;
};

