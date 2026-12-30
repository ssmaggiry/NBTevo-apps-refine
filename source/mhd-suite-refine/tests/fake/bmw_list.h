// The few HMI classes mhd_maps.cpp uses, as plain host code: shown images and texts, posted timers and handlers are kept for the test.
#ifndef FAKE_BMW_LIST_H
#define FAKE_BMW_LIST_H
#include <map>
#include <string>
#include <vector>
namespace bmw {
struct IDispatcher {}; struct Bundle {}; struct RHMIInterfaceVersion { unsigned v; };
template <class C> struct BasicString { std::string s; BasicString(const char* t) : s(t) {} };
struct Parcel {
    std::vector<unsigned> v; mutable size_t at;
    Parcel() : at(0) {}
    void writeUInt32(unsigned x) { v.push_back(x); }
    bool readUInt32(unsigned& x) const { if (at >= v.size()) return false; x = v[at++]; return true; }
    bool readBool(bool& x) const { unsigned u; if (!readUInt32(u)) return false; x = u != 0; return true; }
};
struct ImageID { unsigned id; ImageID(unsigned i) : id(i) {} };
struct Message { Parcel data; Message(unsigned, const Parcel& p) : data(p) {} };
template <class R, class A> struct Delegate {
    void* m_obj; bool (*m_exec)(void*, A);
    template <class T, bool (T::*F)(A)> static bool execImpl(void* o, A a) { return (static_cast<T*>(o)->*F)(a); }
};
struct PluginApp {
    typedef Delegate<bool, const Parcel&> Handler;
    std::map<unsigned, unsigned> image; std::map<unsigned, std::string> text;
    std::map<std::pair<unsigned, unsigned>, Handler> on; std::vector<std::pair<unsigned, Parcel> > posted;
    PluginApp(IDispatcher&, BasicString<char>, unsigned, unsigned, RHMIInterfaceVersion, const Bundle&, const Bundle&) {}
    virtual ~PluginApp() {}
    virtual bool onInit() { return true; }
    virtual bool onFinalize() { return true; }
    virtual bool invokeDataUpdate(unsigned, const Parcel&) { return true; }
    void updateModel(unsigned m, const ImageID& i) { image[m] = i.id; }
    void updateModel(unsigned m, const BasicString<char>& t) { text[m] = t.s; }
    void addHandler(unsigned a, const Handler& h) { on[std::make_pair(a, 0u)] = h; }
    void addHandler(unsigned s, unsigned e, const Handler& h) { on[std::make_pair(s, e)] = h; }
    void post(const Message& m, unsigned delay) { posted.push_back(std::make_pair(delay, m.data)); }
};
}
#endif
