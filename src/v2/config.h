#define WIN32_CERTIFICATE_FILE "..\\cert.pem"
#define LINUX_CERTIFICATE_FILE "../cert.pem"
#define WIN32_PRIVATE_KEY_FILE "..\\key.pem"
#define LINUX_PRIVATE_KEY_FILE "../key.pem"

// The above may work for you, but if you move the executables to a different
// directory, you would likely need the full path, such as:
//
// #define WIN32_CERTIFICATE_FILE "c:\\searchengine\\cert.pem"
// #define LINUX_CERTIFICATE_FILE "/home/username/searchengine/cert.pem"
// #define WIN32_PRIVATE_KEY_FILE "c:\\searchengine\\key.pem"
// #define LINUX_PRIVATE_KEY_FILE "/home/username/searchengine/key.pem"
