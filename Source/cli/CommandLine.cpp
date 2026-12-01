#include "cli.pch.h"
#include "CommandLine.h"

#include <algorithm>

static Cli::CommandLine s_command_line;

Cli::CommandLine Cli::parse(char** argvs, int argc)
{
    std::string cmd_line = "";
    for (int i = 0; i < argc; ++i)
    {
        cmd_line += (i > 0 ? " " : "") + std::string(argvs[i]);
    }
    return Cli::parse(cmd_line);
}

std::string Cli::to_string(CommandLine const& cmd)
{
    std::string result{};
    for (auto const& c : cmd)
    {
        result += c + " ";
    }
    return result.substr(0, result.size() - 1);
}

Cli::CommandLine Cli::parse(std::string cmd_line)
{
    std::string delimiter = " ";

    CommandLine result{};
    // Split string
    {
        size_t pos = 0;
        std::string token;
        while ((pos = cmd_line.find(delimiter)) != std::string::npos)
        {
            result.push_back(cmd_line.substr(0, pos));
            cmd_line.erase(0, pos + delimiter.length());
        }
        if (!cmd_line.empty())
        {
            result.push_back(cmd_line);
        }
    }

    return result;
}

bool Cli::has_arg(CommandLine const& cmd_args, std::string const& arg)
{
    auto it = std::find_if(cmd_args.begin(), cmd_args.end(), [arg](auto const& val)
        { return strstr(val.c_str(), arg.c_str()) != nullptr; });

    if (it != cmd_args.end())
    {
        return true;
    }

    return false;
}

CLI_API bool Cli::has_arg(std::string const& arg)
{
    return has_arg(s_command_line, arg);
}

std::string Cli::get_arg(CommandLine const& cmd_args, std::string const& arg)
{
    auto it = std::find_if(cmd_args.begin(), cmd_args.end(), [arg](auto const& val)
        { return val.rfind(arg, 0) == 0; });
    if (it != cmd_args.end())
    {
        return *it;
    }
    else
    {
        return {};
    }
}

bool Cli::get_bool(CommandLine const& cmd_args, std::string const& arg, bool& val)
{
    std::string result;

    if (!get_string(cmd_args, arg, result))
    {
        // Failed to retrieve the string value.
        return false;
    }

    // #TODO: parse into bool
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c)
        { return (char)tolower(c); });

    if (result == "false" || result == "0")
    {
        val = false;
    }
    else
    {
        val = true;
    }

    return true;
}

bool Cli::get_number(CommandLine const& cmd_args, std::string const& arg, int& number)
{
    std::string result;
    if (!get_string(cmd_args, arg, result))
    {
        // Failed to retrieve the string value.
        return false;
    }

    try
    {
        number = std::stoi(result.c_str());
    }
    catch (...)
    {
        return false;
    }

    return true;
}

CLI_API void Cli::set(CommandLine const& cmd_line)
{
    s_command_line = cmd_line;
}

bool Cli::get_string(CommandLine const& cmd_args, std::string const& arg, std::string& val)
{
    std::string const dashed = "--" + arg;
    std::string const dashed_eq = dashed + "=";
    std::string const plain_eq = arg + "=";

    for (size_t i = 0; i < cmd_args.size(); ++i)
    {
        std::string const& tok = cmd_args[i];
        if (tok == dashed || tok == arg)
        {
            if (i + 1 < cmd_args.size())
            {
                val = cmd_args[i + 1];
                return true;
            }
            return false;
        }
        if (tok.rfind(dashed_eq, 0) == 0)
        {
            val = tok.substr(dashed_eq.size());
            return true;
        }
        if (tok.rfind(plain_eq, 0) == 0)
        {
            val = tok.substr(plain_eq.size());
            return true;
        }
    }

    return false;
}

void Helpers::split_string(std::string_view const& in, std::string_view const& delim, std::string_view& lhs, std::string_view& rhs)
{
    size_t pos = in.find(delim);
    lhs = in.substr(0, pos);
    rhs = in.substr(pos + delim.size());
}

void Helpers::split_string(std::string_view const& in, std::string_view const& delim, std::vector<std::string_view>& result)
{
    result.clear();
    size_t prev = 0;
    size_t pos = in.find(delim);
    while (pos != std::string::npos)
    {
        result.emplace_back(in.begin() + prev, in.begin() + pos);

        prev = pos + 1;
        pos = in.find(delim, prev + 1);
    }

    if (prev < in.size())
    {
        result.emplace_back(in.begin() + prev, in.end());
    }
}

void Helpers::split_lines(std::string_view const& in, std::vector<std::string_view>& lines)
{
    size_t n = 0;

    size_t line_start = 0;
    size_t line_end = 0;
    while (n < in.size())
    {
        if (in[n] == '\n')
        {
            line_end = n - 1;
            lines.emplace_back(in.data() + line_start, 1 + line_end - line_start);

            line_start = n + 1;
        }
        ++n;
    }

    if (line_start < in.size())
    {
        lines.emplace_back(in.data() + line_start, in.size() - line_start);
    }
}
