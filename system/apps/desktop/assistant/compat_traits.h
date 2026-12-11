
#ifndef TYPE_CHECK_H
#define TYPE_CHECK_H

// <type_traits> must be included outside namespace compat (a standard header
// inside a namespace declares std:: as compat::std::).
#if defined( __cplusplus ) && __cplusplus >= 201103L
#include <type_traits>
#endif

namespace compat
{

// 1. Resolve the type trait logic cleanly in one block.
// std::is_same<>::value is C++11; std::is_same_v is C++17 only, and GCC 9.5
// defaults to gnu++14, so the old "__GNUC__ >= 7" test picked is_same_v where
// it doesn't exist.
#if defined( __cplusplus ) && __cplusplus >= 201103L
template <typename T, typename U>
struct is_same
{
	//nomodel -- C98 does not have this, but this is a compat library until we move to a later C++
	static const bool value = std::is_same<T, U>::value;
};
#else
template <typename T, typename U>
struct is_same
{
	static const bool value = false;
};
template <typename T>
struct is_same<T, T>
{
	static const bool value = true;
};
#endif

// 2. The single inline function
template <typename T, typename U>
inline bool are_types_same( const T&, const U& )
{
	return is_same<T, U>::value;
}

} // namespace compat

#endif // TYPE_CHECK_H
