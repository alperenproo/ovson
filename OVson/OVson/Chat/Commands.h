#pragma once
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

class CommandRegistry {
public:
	using CommandHandler = std::function<void(const std::string& args)>;
	static CommandRegistry& instance();
	void registerCommand(const std::string& name, CommandHandler handler);
	bool tryDispatch(const std::string& message);
	bool has(const std::string& name) const { return nameToHandler.count(name) != 0; }
	std::vector<std::string> complete(const std::string& text,
	                                  const std::vector<std::string>& pluginCommands,
	                                  const std::vector<std::string>& players) const;
    void forEachCommand(const std::function<void(const std::string&)>& visitor);

private:
	std::unordered_map<std::string, CommandHandler> nameToHandler;
};

void RegisterDefaultCommands();


