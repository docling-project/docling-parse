// SPDX-License-Identifier: MIT
//
// Writing to a path (4f.3, L112): src/capi/write_path.h, compiled here with its test-only fault hook
// (DPDF_WRITE_PATH_FAULTS; the library is built without it), pins what tests/test_unit_pdf_output.py pins for
// docling_pdf/_pdf_output.py: the mode of a new file, owner and mode kept on replace, links followed (dangling ones
// too), multiply linked and non-regular targets refused, the ACL kept (macOS extended ACL, Linux
// system.posix_acl_access, Windows DACL and owner), and a failed write, ACL copy, fsync or rename leaving the target
// unchanged and no temporary file; plus the change detection, and PdfEditor::write_to_path through the C ABI.
// Arguments: the conformance folder (slice.pdf); the assets come from DOCLING_PDF_RESOURCES.

#include <capi/write_path.h>
#include <docling_pdf.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#if defined(_WIN32)
#  include <windows.h>
#  include <aclapi.h>
#  include <sddl.h>
#else
#  include <sys/stat.h>
#  if defined(__APPLE__)
#    include <sys/acl.h>
#  elif defined(__linux__)
#    include <sys/xattr.h>
#  endif
#endif

namespace dp = docling_pdf;
namespace fs = std::filesystem;

namespace
{
  int failures = 0;

  void check(bool ok, const std::string& what)
  {
    if(not ok)
      {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", what.c_str());
      }
  }

  std::string u8(const fs::path& path)
  {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
  }

  fs::path from_u8(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }

  // A fresh folder under the system's temporary folder, removed afterwards.
  struct folder
  {
    fs::path path;
    folder()
    {
      std::random_device random;
      path = fs::temp_directory_path() / ("dpdf-write-" + std::to_string(random()));
      fs::create_directories(path);
      path = fs::canonical(path);
    }
    ~folder()
    {
      std::error_code code;
#if defined(_WIN32)
      for(const auto& entry : fs::directory_iterator(path, code)) { ::SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL); }
#endif
      fs::remove_all(path, code);
    }
    fs::path operator/(const std::string& name) const { return path / from_u8(name); }
  };

  std::string read(const fs::path& path)
  {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  void put(const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }

  std::vector<std::string> names(const fs::path& dir)
  {
    std::vector<std::string> out;
    for(const auto& entry : fs::directory_iterator(dir)) { out.push_back(u8(entry.path().filename())); }
    std::sort(out.begin(), out.end());
    return out;
  }

  void write(const fs::path& target, const std::string& data) { dpdf_write_path::write(u8(target), data.data(), data.size()); }

  // The message of the dpdf_write_path::failed `body` throws ("" when it does not).
  std::string failure(const std::function<void()>& body)
  {
    try
      {
        body();
      }
    catch(const dpdf_write_path::failed& exc)
      {
        return exc.what();
      }
    catch(const std::exception& exc)
      {
        return std::string("other exception: ") + exc.what();
      }
    return "";
  }

  bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

  std::string fault_step;
  std::function<void()> fault_action;
  int fault(const char* step)
  {
    if(fault_step != step) { return 0; }
    if(fault_action) { fault_action(); return 0; } // a side effect at that step, no failure
    return 1;
  }

#if !defined(_WIN32)
  struct stat stat_of(const fs::path& path)
  {
    struct stat info{};
    ::stat(path.c_str(), &info);
    return info;
  }

  void new_and_replaced_permissions() // test_new_and_replaced_outputs_have_expected_permissions
  {
    folder dir;
    const auto target = dir / "out.pdf";
    write(target, "first");
    check((stat_of(target).st_mode & 07777) == 0600, "a new file has mode 0600");
    ::chmod(target.c_str(), 0640);
    const auto before = stat_of(target);
    write(target, "second");
    const auto after = stat_of(target);
    check(after.st_uid == before.st_uid and after.st_gid == before.st_gid, "owner kept");
    check((after.st_mode & 07777) == 0640, "mode kept");
    check(read(target) == "second" and names(dir.path) == std::vector<std::string>{"out.pdf"}, "replaced, nothing else");
  }
#endif

  // Windows too since L132 (creating a link there needs Developer Mode or SeCreateSymbolicLinkPrivilege; without
  // it the case says SKIPPED, it does not pass).
  void follows_links() // test_path_write_follows_symlinks_including_dangling_links
  {
    folder dir;
    const auto target = dir / "file.pdf";
    const auto alias = dir / "alias.pdf";
    std::error_code code;
    fs::create_symlink("file.pdf", alias, code);
    if(code)
      {
        std::printf("links: SKIPPED, cannot create a symbolic link: %s\n", code.message().c_str());
        return;
      }
    write(alias, "first");
    check(fs::is_symlink(alias) and read(target) == "first", "a dangling link is followed");
    write(alias, "second");
    check(fs::is_symlink(alias) and read(target) == "second", "a link is followed");
    check(names(dir.path) == std::vector<std::string>{"alias.pdf", "file.pdf"}, "no temporary file");
  }

  void refuses_hard_links() // test_path_write_rejects_a_multiply_linked_file
  {
    folder dir;
    const auto target = dir / "file.pdf";
    put(target, "original");
    fs::create_hard_link(target, dir / "alias.pdf");
    check(contains(failure([&] { write(target, "new"); }), "multiple hard links"), "a multiply linked target is refused");
    check(read(target) == "original" and read(dir / "alias.pdf") == "original", "both names unchanged");
    check(names(dir.path) == std::vector<std::string>{"alias.pdf", "file.pdf"}, "no temporary file");
  }

  void refuses_a_folder()
  {
    folder dir;
    fs::create_directory(dir / "sub");
    check(contains(failure([&] { write(dir / "sub", "new"); }), "not a regular file"), "a folder is refused");
    check(contains(failure([&] { write(dir / "none" / "out.pdf", "new"); }), "failed"), "a missing folder fails");
    check(names(dir.path) == std::vector<std::string>{"sub"}, "nothing written");
  }

#if defined(_WIN32)
  void refuses_a_junction() // L132: a junction is not a symbolic link; it is not followed but refused
  {
    folder dir;
    fs::create_directory(dir / "real");
    const auto junction = dir / "junction.pdf";
    const std::string command = "mklink /J \"" + junction.string() + "\" \"" + (dir / "real").string() + "\" >NUL";
    if(std::system(command.c_str()) != 0)
      {
        std::printf("junction: SKIPPED, mklink /J failed\n");
        return;
      }
    check(contains(failure([&] { write(junction, "new"); }), "not a regular file"), "a junction is refused");
    check(fs::is_empty(dir / "real"), "nothing written through the junction");
  }
#endif

  void failures_leave_the_target() // test_failed_path_write_preserves_existing_file_and_cleans_up, and more steps
  {
    for(const std::string step : {"write", "acl", "fsync", "replace"})
      {
        for(const bool existing : {true, false})
          {
            if(step == "acl" and not existing) { continue; } // the ACL is copied from an existing target only
            folder dir;
            const auto target = dir / "out.pdf";
            if(existing) { put(target, "original"); }
            fault_step = step;
            const auto message = failure([&] { write(target, "new"); });
            fault_step.clear();
            const std::string what = step + (existing ? " over a file" : " to a new file");
            check(contains(message, step + " failed"), what + ": the error names the step (" + message + ")");
            check(existing ? read(target) == "original" and names(dir.path) == std::vector<std::string>{"out.pdf"}
                           : names(dir.path).empty(),
                  what + ": the target unchanged, no temporary file");
          }
      }
  }

  void detects_a_change()
  {
    for(const bool existing : {true, false})
      {
        folder dir;
        const auto target = dir / "out.pdf";
        if(existing) { put(target, "original"); }
        fault_step = "fsync"; // another writer replaces (or creates) the target while ours is written
        fault_action = [&] {
          put(dir / "other", "intruder");
          fs::rename(dir / "other", target);
        };
        const auto message = failure([&] { write(target, "new"); });
        fault_step.clear();
        fault_action = nullptr;
        check(contains(message, "changed during the write"), "a changed target is detected (" + message + ")");
        check(read(target) == "intruder" and names(dir.path) == std::vector<std::string>{"out.pdf"},
              "the other writer's file stays, no temporary file");
      }
  }

#if defined(__APPLE__)
  std::string acl_text(const fs::path& path)
  {
    acl_t acl = ::acl_get_link_np(path.c_str(), ACL_TYPE_EXTENDED);
    if(acl == nullptr) { return ""; }
    char* text = ::acl_to_text(acl, nullptr);
    std::string out = text ? text : "";
    ::acl_free(text);
    ::acl_free(acl);
    return out;
  }

  void keeps_the_acl() // test_path_write_preserves_extended_acl
  {
    folder dir;
    const auto target = dir / "out.pdf";
    put(target, "original");
    check(std::system(("chmod +a 'everyone deny execute' '" + target.string() + "'").c_str()) == 0, "chmod +a");
    const auto before = acl_text(target);
    check(not before.empty(), "the target has an extended ACL");
    write(target, "new");
    check(acl_text(target) == before and read(target) == "new", "the extended ACL kept");
    // A new file has none, also in a folder whose ACL is inherited (the temporary file's is cleared).
    check(std::system(("chmod +a 'everyone deny delete,file_inherit' '" + dir.path.string() + "'").c_str()) == 0, "chmod +a");
    put(dir / "probe", "");
    check(not acl_text(dir / "probe").empty(), "the folder's ACL is inherited");
    write(dir / "fresh.pdf", "new");
    check(acl_text(dir / "fresh.pdf").empty(), "a new file has no extended ACL");
    std::system(("chmod -R -N '" + dir.path.string() + "'").c_str()); // the inherited "deny delete" would keep the folder
  }
#elif defined(__linux__)
  std::string acl_bytes(const fs::path& path)
  {
    char buffer[1024];
    const auto size = ::lgetxattr(path.c_str(), "system.posix_acl_access", buffer, sizeof buffer);
    return size < 0 ? "" : std::string(buffer, static_cast<std::size_t>(size));
  }

  void keeps_the_acl() // test_path_write_preserves_posix_acl
  {
    if(std::system("command -v setfacl > /dev/null") != 0)
      {
        std::printf("skipped: the Linux ACL case needs setfacl\n");
        return;
      }
    folder dir;
    const auto target = dir / "out.pdf";
    put(target, "original");
    check(std::system(("setfacl -m u:65534:r '" + target.string() + "'").c_str()) == 0, "setfacl");
    const auto before = acl_bytes(target);
    check(not before.empty(), "the target has a POSIX ACL");
    write(target, "new");
    check(acl_bytes(target) == before and read(target) == "new", "the POSIX ACL kept");
    // A new file has none, also in a folder with a default ACL (the temporary file's is removed).
    check(std::system(("setfacl -d -m u:65534:r '" + dir.path.string() + "'").c_str()) == 0, "setfacl -d");
    put(dir / "probe", "");
    check(not acl_bytes(dir / "probe").empty(), "the folder's default ACL is inherited");
    write(dir / "fresh.pdf", "new");
    check(acl_bytes(dir / "fresh.pdf").empty(), "a new file has no POSIX ACL");
  }
#elif defined(_WIN32)
  std::wstring sddl(const fs::path& path)
  {
    const SECURITY_INFORMATION flags = DACL_SECURITY_INFORMATION | OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if(::GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, flags, nullptr, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
      {
        return L"";
      }
    LPWSTR text = nullptr;
    ::ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1, flags, &text, nullptr);
    std::wstring out = text ? text : L"";
    ::LocalFree(text);
    ::LocalFree(descriptor);
    return out;
  }

  void keeps_the_acl() // test_windows_path_write_preserves_security_descriptor
  {
    folder dir;
    const auto target = dir / "out.pdf";
    write(target, "first");
    PACL acl = nullptr, extended = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    check(::GetNamedSecurityInfoW(target.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &acl,
                                  nullptr, &descriptor) == ERROR_SUCCESS, "read the DACL");
    BYTE system[SECURITY_MAX_SID_SIZE];
    DWORD size = sizeof system;
    ::CreateWellKnownSid(WinLocalSystemSid, nullptr, system, &size);
    EXPLICIT_ACCESSW access{};
    access.grfAccessPermissions = FILE_GENERIC_READ;
    access.grfAccessMode = GRANT_ACCESS;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.ptstrName = reinterpret_cast<LPWSTR>(system);
    check(::SetEntriesInAclW(1, &access, acl, &extended) == ERROR_SUCCESS, "add an ACE");
    check(::SetNamedSecurityInfoW(const_cast<LPWSTR>(target.c_str()), SE_FILE_OBJECT,
                                  DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                  extended, nullptr) == ERROR_SUCCESS, "set a protected DACL");
    ::LocalFree(extended);
    ::LocalFree(descriptor);
    const auto before = sddl(target);
    check(before.find(L"SY") != std::wstring::npos and before.find(L"D:P") != std::wstring::npos, "the DACL was set");
    write(target, "second");
    check(sddl(target) == before, "DACL and owner kept");
    check(read(target) == "second" and names(dir.path) == std::vector<std::string>{"out.pdf"}, "replaced, nothing else");

    // A read-only target is not replaced (as os.replace after _pdf_output.py copied the attribute).
    ::SetFileAttributesW(target.c_str(), FILE_ATTRIBUTE_READONLY);
    check(contains(failure([&] { write(target, "third"); }), "replace failed"), "a read-only target is refused");
    check(read(target) == "second" and names(dir.path) == std::vector<std::string>{"out.pdf"},
          "a read-only target unchanged, no temporary file");
  }
#endif

  // PdfEditor::write_to_path through the C ABI (no fault hook there).
  void editor_writes(const fs::path& conformance)
  {
    folder dir;
    const dp::PdfEditor editor(dp::Source::from_file(u8(conformance / "slice.pdf")));
    const auto target = dir / "café-東京.pdf";
    editor.write_to_path(u8(target));
    check(dp::page_count(dp::Source::from_file(u8(target))) == 2, "the written file opens (a UTF-8 name)");
    editor.write_to_path(u8(target));
    check(dp::page_count(dp::Source::from_file(u8(target))) == 2, "replaced");
    check(names(dir.path) == std::vector<std::string>{"café-東京.pdf"}, "no temporary file");

    fs::create_hard_link(target, dir / "alias.pdf");
    bool refused = false;
    try
      {
        editor.write_to_path(u8(target));
      }
    catch(const dp::WriteError& exc)
      {
        refused = contains(exc.what(), "multiple hard links");
      }
    check(refused, "WriteError for a multiply linked target");
    for(const auto& path : {std::string(), std::string("a\0b", 3)})
      {
        bool invalid = false;
        try
          {
            editor.write_to_path(path);
          }
        catch(const dp::InvalidArgumentError&)
          {
            invalid = true;
          }
        check(invalid, "InvalidArgumentError for an empty path or a NUL byte");
      }
  }
}

int main(int argc, char** argv)
{
  if(argc < 2)
    {
      std::fprintf(stderr, "usage: write_path <conformance folder>\n");
      return 2;
    }
  dpdf_write_path::fault = &fault;
  const auto run = [](const char* name, const std::function<void()>& test) {
    try
      {
        test();
      }
    catch(const std::exception& exc)
      {
        check(false, std::string(name) + ": " + exc.what());
      }
  };
#if !defined(_WIN32)
  run("permissions", new_and_replaced_permissions);
#endif
  run("links", follows_links);
  run("hard links", refuses_hard_links);
  run("folder", refuses_a_folder);
#if defined(_WIN32)
  run("junction", refuses_a_junction);
#endif
  run("failures", failures_leave_the_target);
  run("change", detects_a_change);
#if defined(__APPLE__) or defined(__linux__) or defined(_WIN32)
  run("acl", keeps_the_acl);
#endif
  run("editor", [&] { editor_writes(argv[1]); });
  std::printf("write_path: %d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
