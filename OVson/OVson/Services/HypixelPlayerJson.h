#pragma once

#include "../Utils/Json.h"
#include "Hypixel.h"

namespace HypixelJson {

const Json::Value *playerObject(const Json::Value *root);

bool readIdentity(const Json::Value *player, Hypixel::PlayerStats &ps);

void readNetwork(const Json::Value *player, const Json::Value *root, Hypixel::PlayerStats &ps);

const Json::Value *bedwarsObject(const Json::Value *player, const Json::Value *root);

void readBedwars(const Json::Value *bedwars, const Json::Value *root, Hypixel::PlayerStats &ps);

}  // namespace HypixelJson
