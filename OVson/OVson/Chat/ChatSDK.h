#pragma once
#include <string>
#include "../SDK/Minecraft.h"

namespace ChatSDK {
	bool sendClientChat(const std::string& text);
	bool showClientMessage(const std::string& text);
	bool showJsonMessage(const std::string& json,
	                     const std::string& fallback = std::string());
	bool showTagsMessage(const std::string& msg,
	                     const std::vector<std::pair<std::string, std::string>>& tags);
	bool showActionBar(const std::string& text);
	bool showTitle(const std::string& title, const std::string& subtitle,
	               int fadeIn, int stay, int fadeOut);
	bool clearChat();
	std::vector<std::string> getChatHistory(int maxCount);
	std::vector<std::string> getSentHistory(int maxCount);
	void addToSentHistory(const std::string& text);
	std::string getLatestChatMessage();
	std::vector<std::string> getNewMessages();


	std::string formatPrefix();
	void setPrefix(const std::string& prefix);
	bool isOwnMessage(const std::string& plainLine);
	bool showPrefixed(const std::string& message);
	bool showPrefixedf(const char* fmt, ...);
	void initialize();
}


