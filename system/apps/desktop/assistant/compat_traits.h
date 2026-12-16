
#ifndef TYPE_CHECK_H
#define TYPE_CHECK_H

#include <type_traits>


// 2. The single inline function
template <typename T, typename U>
inline bool are_types_same( const T&, const U& )
{
	return std::is_same<T, U>::value;
}


#endif // TYPE_CHECK_H
