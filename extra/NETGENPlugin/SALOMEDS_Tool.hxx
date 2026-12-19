// Stand-in for the SALOMEDS_Tool class of SALOME KERNEL (src/TOOLSDS), which
// cannot be used here because it depends on CORBA. It provides only the
// temporary file helpers that NETGENPlugin uses.

#ifndef SALOMEDS_TOOL_HXX
#define SALOMEDS_TOOL_HXX

#include <Basics_DirUtils.hxx>

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

class SALOMEDS_Tool
{
public:
  typedef std::vector<std::string> ListOfFiles;

  // Create a new temporary directory and return its path, which ends with a
  // separator. The parent directory can be set with SALOME_TMP_DIR.
  static std::string GetTmpDir()
  {
    return Kernel_Utils::GetTmpDirByEnv("SALOME_TMP_DIR");
  }

  // Delete the given files of a directory, and the directory itself if asked
  // to and it is empty. theDirectory must end with a separator.
  static void RemoveTemporaryFiles(const std::string& theDirectory,
                                   const ListOfFiles& theFiles,
                                   const bool         IsDirDeleted)
  {
    std::error_code ignored;
    for (const std::string& aFile : theFiles)
      std::filesystem::remove(theDirectory + aFile, ignored);
    if (IsDirDeleted)
      std::filesystem::remove(theDirectory, ignored);
  }

  // Return the file name of a path without its directory and extension.
  static std::string GetNameFromPath(const std::string& thePath)
  {
    std::string aName = thePath.substr(separator(thePath) + 1);
    return aName.substr(0, aName.rfind('.'));
  }

  // Return the directory of a path, ending with a separator.
  static std::string GetDirFromPath(const std::string& thePath)
  {
    if (thePath.empty())
      return "";
    const std::string::size_type aPos = separator(thePath);
    if (aPos == std::string::npos)
      return thePath + "/";
    return thePath.substr(0, aPos + 1);
  }

private:
  // Position of the last directory separator, or npos (which is -1).
  static std::string::size_type separator(const std::string& thePath)
  {
    return thePath.find_last_of("/\\");
  }
};

#endif
