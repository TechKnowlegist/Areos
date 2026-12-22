// syscall.h - system calls: the things a program can ask AREOS to do.
//
// A program can't touch hardware or kernel memory itself. Instead it puts a
// request number and some details in registers and runs one special
// instruction. AREOS does the job and hands back an answer.
//
//             number   details        answer   instruction
//   x86-64    rax      rdi, rsi, rdx  rax      int 0x80
//   ARM64     x8       x0, x1, x2     x0       svc 0xA5
//
// This list is the AREOS "API". The same numbers are in apps/include/areos.h,
// which is what programs use. KEEP THE TWO IN SYNC.

#ifndef AREOS_SYSCALL_H
#define AREOS_SYSCALL_H

#define SYS_EXIT             0   // exit(code)                 - end the program
#define SYS_WRITE            1   // write(text, length)        - print text
#define SYS_READ_KEY         2   // read_key()                 - wait for a key, return it
#define SYS_SLEEP_MS         3   // sleep_ms(ms)               - pause
#define SYS_TIME_MS          4   // time_ms()                  - ms since AREOS started
#define SYS_MORE_MEMORY      5   // more_memory(bytes)         - get zeroed memory, returns address or 0
#define SYS_SET_COLOR        6   // set_color(0xRRGGBB)        - change the text color
#define SYS_GRAPHICS_START   7   // graphics_start()           - returns (screen width << 32) | height
#define SYS_GRAPHICS_DRAW    8   // graphics_draw(pixels, w, h) - show a 0x00RRGGBB picture
#define SYS_GRAPHICS_STOP    9   // graphics_stop()            - back to text
#define SYS_KEY_EVENT        10  // key_event()                - 0 if none, else key | pressed << 8 | character << 16
#define SYS_MOUSE_EVENT      11  // mouse_event()              - 0 if none, else see areos.h
#define SYS_DATE_TIME        12  // date_time()                - packed date and time, see areos.h
#define SYS_SETTING_GET      13  // setting_get(id)            - a setting's value
#define SYS_SETTING_SET      14  // setting_set(id, value)
#define SYS_APP_NAME         15  // app_name(index, buffer, size) - name of app number `index`
#define SYS_LAUNCH           16  // launch(name, come_back)    - run an app after this one exits
#define SYS_POWER            17  // power(0 = off, 1 = restart)
#define SYS_SPEECH           18  // speech(0 = stop talking, 1 = say text at pointer)
#define SYS_NET_LOOKUP       19  // net_lookup(name)              - name to address (0 = not found)
#define SYS_TCP_CONNECT      20  // tcp_connect(address, port)    - handle, or error
#define SYS_TCP_SEND         21  // tcp_send(handle, data, length) - bytes accepted
#define SYS_TCP_RECEIVE      22  // tcp_receive(handle, buffer, max) - bytes, 0 = none yet, error = finished
#define SYS_TCP_CLOSE        23  // tcp_close(handle)
#define SYS_NET_ADDRESS      24  // net_address()                - our address (0 = no network)
#define SYS_FILE_OPEN        25  // file_open(path, mode) - handle, or a negative error
#define SYS_FILE_READ        26  // file_read(handle, buffer, length) - bytes, 0 = the end
#define SYS_FILE_WRITE       27  // file_write(handle, data, length) - bytes
#define SYS_FILE_SEEK        28  // file_seek(handle, offset)
#define SYS_FILE_SIZE        29  // file_size(handle)
#define SYS_FILE_CLOSE       30  // file_close(handle)
#define SYS_FOLDER_OPEN      31  // folder_open(path) - handle
#define SYS_FOLDER_NEXT      32  // folder_next(handle, info) - 1, or 0 when finished
#define SYS_FOLDER_MAKE      33  // folder_make(path)
#define SYS_FILE_REMOVE      34  // file_remove(path) - also removes an empty folder
#define SYS_FILE_RENAME      35  // file_rename(from, to) - moves, too
#define SYS_DISK_INFO        36  // disk_info(info)
#define SYS_SOUND_ROOM       37  // sound_room() - frames that can be queued now
#define SYS_SOUND_PLAY       38  // sound_play(samples, frames) - 48 kHz stereo; frames accepted
#define SYS_SET_ARGUMENT     39  // set_argument(text) - for the next app launched
#define SYS_GET_ARGUMENT     40  // get_argument(buffer, size) - what this app was given
#define SYS_COUNT            41

struct interrupt_frame;
void syscall_dispatch(struct interrupt_frame *frame);

#endif
