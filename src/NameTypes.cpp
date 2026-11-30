#include "NameTypes.h"

/// ResourceName

Result<ResourceName>
ResourceName::Create(const std::string_view name)
{
    GG_CHECKB(name.size() <= detail::kResourceNameLength, "Resource name too long: {}", name);
    return ResourceName(name);
}

/// FilePath
Result<FilePath>
FilePath::Create(const std::string_view name)
{
    GG_CHECKB(name.size() <= detail::kMaxFilePathLength, "File path too long: {}", name);
    return FilePath(name);
}

/// Returns the file name component of the path, excluding the directory.
std::string_view
FilePath::GetFileName() const
{
    std::string_view stem = *this;
    auto lastSlash = stem.find_last_of("/\\");
    if(lastSlash != std::string_view::npos)
    {
        stem.remove_prefix(lastSlash + 1);
    }
    return stem;
}

/// Returns the directory component of the path, excluding the file name.
std::string_view
FilePath::GetDirectory() const
{
    std::string_view stem = *this;
    auto lastSlash = stem.find_last_of("/\\");
    if(lastSlash != std::string_view::npos)
    {
        stem.remove_suffix(stem.size() - lastSlash - 1);
    }
    else
    {
        stem = "";
    }
    return stem;
}

/// Returns the file extension, including the dot, or an empty string if none exists.
std::string_view
FilePath::GetExtension() const
{
    std::string_view fn = GetFileName();
    auto dot = fn.find_last_of('.');
    if(dot != std::string_view::npos)
    {
        fn.remove_prefix(dot);
    }
    else
    {
        fn = "";
    }
    return fn;
}

/// Returns the file name without the directory and without the extension.
std::string_view
FilePath::GetStem() const
{
    std::string_view fn = GetFileName();
    auto dot = fn.find_last_of('.');
    if(dot != std::string_view::npos)
    {
        fn.remove_suffix(fn.size() - dot);
    }
    return fn;
}