//-*-C++-*-

// Writing a PDF to a path (4f.3, L112): a port of docling_pdf/_pdf_output.py's write_path. The real path is
// resolved (symbolic links followed, dangling ones too); a target that is not a regular file or has several hard
// links is refused; the bytes go to a temporary sibling that gets the target's owner, mode and ACL (macOS extended
// ACL, Linux system.posix_acl_access, Windows DACL and owner), is flushed to disk and then renamed over the target,
// unless the target changed meanwhile; then the directory is flushed where the platform has a call for it. Every
// failure leaves the target as it was and removes the temporary file.

#ifndef DPDF_WRITE_PATH_H
#define DPDF_WRITE_PATH_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <aclapi.h>
#  include <sddl.h>
#  pragma comment(lib, "advapi32.lib")
#else
#  include <cerrno>
#  include <climits>
#  include <cstdlib>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <unistd.h>
#  if defined(__APPLE__)
#    include <sys/acl.h>
#  elif defined(__linux__)
#    include <sys/xattr.h>
#  endif
#endif

namespace dpdf_write_path
{
  // A failed write (Python's WriteError): DPDF_ERR_WRITE.
  struct failed : std::runtime_error
  {
    using std::runtime_error::runtime_error;
  };

#if defined(DPDF_WRITE_PATH_FAULTS)
  // Test-only (tests/cpp/test_write_path.cpp compiles this header with the macro; the library never does): called
  // before the steps "write", "acl", "fsync" and "replace"; nonzero fails that step as an OS error would.
  inline int (*fault)(const char* step) = nullptr;
  inline bool injected(const char* step) { return fault != nullptr and fault(step) != 0; }
#else
  inline bool injected(const char*) { return false; }
#endif

  namespace detail
  {
    namespace fs = std::filesystem;

    inline std::string utf8(const fs::path& path)
    {
      const auto text = path.u8string();
      return std::string(text.begin(), text.end());
    }

    [[noreturn]] inline void raise(const std::string& what, std::error_code code, const fs::path& path)
    {
      throw failed(what + ": " + code.message() + ": " + utf8(path));
    }

    // os.path.realpath's last component: its symbolic links are followed (40 at most), even when they dangle.
    // Another kind of link (a Windows junction or mount point) is not followed; target_stat refuses it.
    inline fs::path follow_links(const fs::path& target)
    {
      fs::path path = fs::absolute(target);
      for(int links = 0; links < 40; ++links)
        {
          std::error_code code;
          if(not fs::is_symlink(fs::symlink_status(path, code))) { break; }
          const fs::path next = fs::read_symlink(path, code);
          if(code) { raise("readlink failed", code, path); }
          path = next.is_absolute() ? next : path.parent_path() / next;
        }
      return path;
    }

#if defined(_WIN32)
    inline std::error_code last_error() { return {static_cast<int>(::GetLastError()), std::system_category()}; }
    inline std::error_code fault_code() { return {ERROR_WRITE_FAULT, std::system_category()}; }

    // A regular file's identity (Python's lstat: st_dev, st_ino), or none when nothing is there.
    struct identity
    {
      DWORD volume;
      DWORD high;
      DWORD low;
      bool operator==(const identity&) const = default;
    };

    inline std::optional<identity> target_stat(const fs::path& path)
    {
      HANDLE handle = ::CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
      if(handle == INVALID_HANDLE_VALUE)
        {
          const DWORD error = ::GetLastError();
          if(error == ERROR_FILE_NOT_FOUND or error == ERROR_PATH_NOT_FOUND) { return std::nullopt; }
          raise("stat failed", {static_cast<int>(error), std::system_category()}, path);
        }
      BY_HANDLE_FILE_INFORMATION info{};
      FILE_ATTRIBUTE_TAG_INFO tag{};
      const bool read = ::GetFileInformationByHandle(handle, &info)
                        and ::GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof tag);
      const auto code = last_error();
      ::CloseHandle(handle);
      if(not read) { raise("stat failed", code, path); }
      // Python's lstat: a link (a name-surrogate reparse point) or a directory is not a regular file
      const bool link = (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) and IsReparseTagNameSurrogate(tag.ReparseTag);
      if(link or (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
          throw failed("PDF output target is not a regular file: " + utf8(path));
        }
      if(info.nNumberOfLinks != 1) { throw failed("PDF output target has multiple hard links: " + utf8(path)); }
      return identity{info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow};
    }

    // os.path.realpath: the links followed (dangling ones too, as POSIX), the folder canonical.
    inline fs::path real_path(const fs::path& target)
    {
      const fs::path path = follow_links(target);
      return fs::weakly_canonical(path.parent_path()) / path.filename();
    }

    // A temporary sibling with a protected DACL granting the user full access (_windows_temporary).
    struct temporary
    {
      fs::path path;
      HANDLE handle = INVALID_HANDLE_VALUE;
      bool kept = false;

      explicit temporary(const fs::path& parent);
      temporary(const temporary&) = delete;
      temporary& operator=(const temporary&) = delete;
      ~temporary();

      void close();

      void write(const char* data, std::size_t size);

      void sync();
    };

    inline temporary::temporary(const fs::path& parent)
    {
      HANDLE token = nullptr;
      if(not ::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token)) { raise("create failed", last_error(), parent); }
      DWORD size = 0;
      ::GetTokenInformation(token, TokenUser, nullptr, 0, &size);
      std::vector<std::uint8_t> user(size);
      const bool got = ::GetTokenInformation(token, TokenUser, user.data(), size, &size);
      const auto code = last_error();
      ::CloseHandle(token);
      if(not got) { raise("create failed", code, parent); }
      LPWSTR sid = nullptr;
      if(not ::ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid, &sid))
        {
          raise("create failed", last_error(), parent);
        }
      // SDDL, as _windows_temporary (pywin32's SetSecurityDescriptorControl fails on ARM64)
      const std::wstring sddl = L"D:P(A;;FA;;;" + std::wstring(sid) + L")";
      ::LocalFree(sid);
      PSECURITY_DESCRIPTOR descriptor = nullptr;
      if(not ::ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr))
        {
          raise("create failed", last_error(), parent);
        }
      SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
      std::random_device random;
      DWORD error = ERROR_FILE_EXISTS;
      for(int attempt = 0; attempt < 10 and handle == INVALID_HANDLE_VALUE; ++attempt)
        {
          static const char digits[] = "0123456789abcdef";
          std::string name = ".docling-";
          for(int i = 0; i < 24; ++i) { name += digits[random() % 16]; }
          path = parent / name;
          handle = ::CreateFileW(path.c_str(), GENERIC_ALL, 0, &attributes, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
          error = ::GetLastError();
          if(handle == INVALID_HANDLE_VALUE and error != ERROR_FILE_EXISTS and error != ERROR_ALREADY_EXISTS) { break; }
        }
      ::LocalFree(descriptor);
      if(handle == INVALID_HANDLE_VALUE)
        {
          raise("create failed", {static_cast<int>(error), std::system_category()}, parent);
        }
    }

    inline temporary::~temporary()
    {
      if(handle != INVALID_HANDLE_VALUE) { ::CloseHandle(handle); } // never throws here
      if(not kept) { ::DeleteFileW(path.c_str()); }
    }

    inline void temporary::close()
    {
      if(handle != INVALID_HANDLE_VALUE)
        {
          const bool closed = ::CloseHandle(handle);
          handle = INVALID_HANDLE_VALUE;
          if(not closed) { raise("close failed", last_error(), path); }
        }
    }

    inline void temporary::write(const char* data, std::size_t size)
    {
      while(size > 0)
        {
          DWORD count = 0;
          const DWORD chunk = static_cast<DWORD>(size < (1u << 30) ? size : (1u << 30));
          const bool fake = injected("write");
          if(fake or not ::WriteFile(handle, data, chunk, &count, nullptr) or count == 0)
            {
              raise("write failed", fake ? fault_code() : last_error(), path);
            }
          data += count;
          size -= count;
        }
    }

    inline void temporary::sync()
    {
      const bool fake = injected("fsync");
      if(fake or not ::FlushFileBuffers(handle)) { raise("fsync failed", fake ? fault_code() : last_error(), path); }
    }

    inline bool same_sid(PSID a, PSID b) { return a != nullptr and b != nullptr and ::EqualSid(a, b); }

    // The target's DACL (protected or not) and, where they differ, its owner and group (_windows_acl).
    inline void copy_security(temporary& tmp, const fs::path& source)
    {
      if(injected("acl")) { raise("acl failed", fault_code(), source); }
      PSID owner = nullptr, group = nullptr, own = nullptr, own_group = nullptr;
      PACL acl = nullptr;
      PSECURITY_DESCRIPTOR existing = nullptr, mine = nullptr;
      const SECURITY_INFORMATION ownership = OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION;
      DWORD error = ::GetNamedSecurityInfoW(source.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | ownership,
                                            &owner, &group, &acl, nullptr, &existing);
      if(error == ERROR_SUCCESS)
        {
          error = ::GetSecurityInfo(tmp.handle, SE_FILE_OBJECT, ownership, &own, &own_group, nullptr, nullptr, &mine);
        }
      if(error == ERROR_SUCCESS)
        {
          SECURITY_INFORMATION flags = DACL_SECURITY_INFORMATION;
          if(not same_sid(owner, own)) { flags |= OWNER_SECURITY_INFORMATION; }
          if(not same_sid(group, own_group)) { flags |= GROUP_SECURITY_INFORMATION; }
          SECURITY_DESCRIPTOR_CONTROL control = 0;
          DWORD revision = 0;
          if(not ::GetSecurityDescriptorControl(existing, &control, &revision)) { error = ::GetLastError(); }
          flags |= (control & SE_DACL_PROTECTED) ? PROTECTED_DACL_SECURITY_INFORMATION
                                                 : UNPROTECTED_DACL_SECURITY_INFORMATION;
          if(error == ERROR_SUCCESS)
            {
              error = ::SetSecurityInfo(tmp.handle, SE_FILE_OBJECT, flags,
                                        (flags & OWNER_SECURITY_INFORMATION) ? owner : nullptr,
                                        (flags & GROUP_SECURITY_INFORMATION) ? group : nullptr, acl, nullptr);
            }
        }
      ::LocalFree(existing);
      ::LocalFree(mine);
      if(error != ERROR_SUCCESS) { raise("acl failed", {static_cast<int>(error), std::system_category()}, source); }
    }

    inline void write(const fs::path& target, const char* data, std::size_t size)
    {
      const fs::path resolved = real_path(target);
      const fs::path parent = resolved.parent_path();
      const auto original = target_stat(resolved);
      temporary tmp(parent);
      tmp.write(data, size);
      // No mode: Windows' mode is the read-only attribute, and a read-only target cannot be replaced (MoveFileExW
      // refuses it, as os.replace does after _pdf_output.py copies the attribute).
      if(original) { copy_security(tmp, resolved); }
      tmp.sync();
      tmp.close();
      if(target_stat(resolved) != original)
        {
          throw failed("PDF output target changed during the write: " + utf8(resolved));
        }
      const bool fake = injected("replace");
      if(fake or not ::MoveFileExW(tmp.path.c_str(), resolved.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
          raise("replace failed", fake ? fault_code() : last_error(), resolved);
        }
      tmp.kept = true;
    }
#else
    inline std::error_code os_error(int code = errno) { return {code, std::generic_category()}; }

    inline bool unsupported(int code) { return code == ENOTSUP or code == EOPNOTSUPP; }

    inline std::optional<struct stat> target_stat(const fs::path& path)
    {
      struct stat info{};
      if(::lstat(path.c_str(), &info) != 0)
        {
          if(errno == ENOENT) { return std::nullopt; }
          raise("stat failed", os_error(), path);
        }
      if(not S_ISREG(info.st_mode)) { throw failed("PDF output target is not a regular file: " + utf8(path)); }
      if(info.st_nlink != 1) { throw failed("PDF output target has multiple hard links: " + utf8(path)); }
      return info;
    }

    // os.path.realpath: the last component's links are followed even when they dangle; the folder is canonical.
    inline fs::path real_path(const fs::path& target)
    {
      const fs::path path = follow_links(target);
      char* folder = ::realpath(path.parent_path().c_str(), nullptr);
      if(folder == nullptr) { raise("realpath failed", os_error(), path.parent_path()); }
      fs::path resolved = fs::path(folder) / path.filename();
      std::free(folder);
      return resolved;
    }

    struct temporary
    {
      fs::path path;
      int fd = -1;
      bool kept = false;

      explicit temporary(const fs::path& parent);
      temporary(const temporary&) = delete;
      temporary& operator=(const temporary&) = delete;
      ~temporary();

      void close();

      void write(const char* data, std::size_t size);

      void sync();
    };

    inline temporary::temporary(const fs::path& parent)
    {
      std::string name = (parent / ".docling-XXXXXX").string();
      fd = ::mkstemp(name.data()); // mode 0600, as tempfile.mkstemp
      if(fd < 0) { raise("create failed", os_error(), parent); }
      path = name;
    }

    inline temporary::~temporary()
    {
      if(fd >= 0) { ::close(fd); }
      if(not kept) { ::unlink(path.c_str()); }
    }

    inline void temporary::close()
    {
      const int closed = ::close(fd);
      fd = -1;
      if(closed != 0) { raise("close failed", os_error(), path); }
    }

    inline void temporary::write(const char* data, std::size_t size)
    {
      while(size > 0)
        {
          const ssize_t count = injected("write") ? (errno = EIO, -1) : ::write(fd, data, size);
          if(count < 0 and errno == EINTR) { continue; }
          if(count <= 0) { raise("write failed", os_error(count < 0 ? errno : EIO), path); }
          data += count;
          size -= static_cast<std::size_t>(count);
        }
    }

    inline void temporary::sync()
    {
      if(injected("fsync") ? (errno = EIO, true) : ::fsync(fd) != 0) { raise("fsync failed", os_error(), path); }
    }

#  if defined(__APPLE__)
    // _darwin_acl: the extended ACL of `source` (none: an empty one) on the temporary file.
    inline void set_acl(temporary& tmp, const fs::path* source)
    {
      acl_t acl = nullptr;
      if(source != nullptr)
        {
          if(injected("acl")) { raise("acl failed", os_error(EIO), *source); }
          acl = ::acl_get_link_np(source->c_str(), ACL_TYPE_EXTENDED);
          if(acl == nullptr)
            {
              if(unsupported(errno)) { return; }
              if(errno != ENOENT and errno != ENODATA) { raise("acl failed", os_error(), *source); }
            }
        }
      if(acl == nullptr and (acl = ::acl_init(0)) == nullptr) { raise("acl failed", os_error(), tmp.path); }
      const int set = ::acl_set_fd_np(tmp.fd, acl, ACL_TYPE_EXTENDED);
      const int code = errno;
      ::acl_free(acl);
      if(set != 0 and not unsupported(code)) { raise("acl failed", os_error(code), tmp.path); }
    }
#  elif defined(__linux__)
    // _linux_acl: the system.posix_acl_access attribute of `source` (none: removed) on the temporary file.
    inline void set_acl(temporary& tmp, const fs::path* source)
    {
      static const char name[] = "system.posix_acl_access";
      if(source != nullptr)
        {
          if(injected("acl")) { raise("acl failed", os_error(EIO), *source); }
          std::vector<char> value;
          ssize_t size = ::lgetxattr(source->c_str(), name, nullptr, 0);
          while(size >= 0)
            {
              value.resize(static_cast<std::size_t>(size) + 1);
              size = ::lgetxattr(source->c_str(), name, value.data(), value.size());
              if(size >= 0 or errno != ERANGE) { break; }
              size = ::lgetxattr(source->c_str(), name, nullptr, 0);
            }
          if(size >= 0)
            {
              if(::fsetxattr(tmp.fd, name, value.data(), static_cast<std::size_t>(size), 0) != 0)
                {
                  raise("acl failed", os_error(), tmp.path);
                }
              return;
            }
          if(not unsupported(errno) and errno != ENODATA) { raise("acl failed", os_error(), *source); }
        }
      if(::fremovexattr(tmp.fd, name) != 0 and not unsupported(errno) and errno != ENODATA)
        {
          raise("acl failed", os_error(), tmp.path);
        }
    }
#  else
    inline void set_acl(temporary&, const fs::path*) {}
#  endif

    inline void sync_directory(const fs::path& parent)
    {
#  if defined(O_DIRECTORY)
      const int fd = ::open(parent.c_str(), O_RDONLY | O_DIRECTORY);
      if(fd < 0) { raise("fsync failed", os_error(), parent); }
      const int synced = ::fsync(fd);
      const int code = errno;
      ::close(fd);
      if(synced != 0 and not unsupported(code) and code != EINVAL) { raise("fsync failed", os_error(code), parent); }
#  endif
    }

    inline void write(const fs::path& target, const char* data, std::size_t size)
    {
      const fs::path resolved = real_path(target);
      const fs::path parent = resolved.parent_path();
      const auto original = target_stat(resolved);
      temporary tmp(parent);
      set_acl(tmp, nullptr);
      tmp.write(data, size);
      if(original)
        {
          struct stat mine{};
          if(::fstat(tmp.fd, &mine) != 0) { raise("stat failed", os_error(), tmp.path); }
          if((mine.st_uid != original->st_uid or mine.st_gid != original->st_gid)
             and ::fchown(tmp.fd, original->st_uid, original->st_gid) != 0)
            {
              raise("chown failed", os_error(), tmp.path);
            }
          if(::fchmod(tmp.fd, original->st_mode & 07777) != 0) { raise("chmod failed", os_error(), tmp.path); }
          set_acl(tmp, &resolved);
        }
      tmp.sync();
      tmp.close();
      const auto current = target_stat(resolved);
      if(original.has_value() != current.has_value()
         or (original and (original->st_dev != current->st_dev or original->st_ino != current->st_ino)))
        {
          throw failed("PDF output target changed during the write: " + utf8(resolved));
        }
      if(injected("replace") ? (errno = EIO, true) : ::rename(tmp.path.c_str(), resolved.c_str()) != 0)
        {
          raise("replace failed", os_error(), resolved);
        }
      tmp.kept = true;
      sync_directory(parent);
    }
#endif
  }

  // `utf8_path` names the target (UTF-8; wide on Windows). An empty path or one with a NUL byte is
  // std::invalid_argument, as is text that is not UTF-8 on Windows; every OS failure is `failed`.
  inline void write(const std::string& utf8_path, const char* data, std::size_t size)
  {
    if(utf8_path.empty() or utf8_path.find('\0') != std::string::npos)
      {
        throw std::invalid_argument("the output path is empty or holds a NUL byte");
      }
    std::filesystem::path path;
    try
      {
        path = std::filesystem::path(std::u8string(utf8_path.begin(), utf8_path.end()));
      }
    catch(const std::exception&)
      {
        throw std::invalid_argument("the output path is not UTF-8");
      }
    try
      {
        detail::write(path, data, size);
      }
    catch(const std::system_error& exc) // std::filesystem's errors
      {
        throw failed(exc.what());
      }
  }
}

#endif
