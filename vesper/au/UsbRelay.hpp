// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <CoreAudio/HostTime.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

struct UsbRelay {
    static constexpr unsigned Capacity = 16384;
    enum Status : unsigned { Idle, Starting, Running, Permission, NoDevice };
    std::atomic<uint64_t> request, updated;
    std::atomic<unsigned> formatEpoch, rate, quantum, published, status;
    std::atomic<uint32_t> stereo[Capacity];

    static UsbRelay *map() {
        static_assert(std::atomic<uint64_t>::is_always_lock_free && std::atomic<uint32_t>::is_always_lock_free);
        char name[32];
        std::snprintf(name, sizeof name, "/vesperti.pcm.v1.%u", getuid());
        int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd >= 0) {
            if (ftruncate(fd, sizeof(UsbRelay))) { close(fd); shm_unlink(name); return nullptr; }
        } else fd = shm_open(name, O_RDWR, 0);
        if (fd < 0) return nullptr;
        struct stat st{};
        void *base = MAP_FAILED;
        if (!fstat(fd, &st) && st.st_uid == getuid() && st.st_size >= sizeof(UsbRelay))
            base = mmap(nullptr, sizeof(UsbRelay), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        return base == MAP_FAILED ? nullptr : static_cast<UsbRelay *>(base);
    }
    void unmap() { munmap(this, sizeof *this); }
};
