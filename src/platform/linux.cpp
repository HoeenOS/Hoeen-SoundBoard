#include "platform.hpp"
#include <fcntl.h>
#include <gio/gio.h>
#include <sys/file.h>

namespace Soundux::Platform
{
    void run(GMainLoop *loop)
    {
        g_main_loop_run(loop);
    }
    void setShortcuts(const std::set<std::string> &) {}
    void setTexts() {}
    bool trash(const std::string &path, std::string &message)
    {
        //* GIO's trash also works on other drives and writes a correct .trashinfo (upstream wrote the path
        //* unescaped, so files with spaces or umlauts could not be restored)
        GError *error = nullptr;
        auto *file = g_file_new_for_path(path.c_str());
        bool success = g_file_trash(file, nullptr, &error);
        g_object_unref(file);
        if (!success)
        {
            message = error->message;
            g_error_free(error);
        }
        return success;
    }
    bool lock(const std::string &folder)
    {
        //* Open until the process ends
        auto file = ::open((folder + "/service.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        return file >= 0 && ::flock(file, LOCK_EX | LOCK_NB) == 0;
    }
} // namespace Soundux::Platform
