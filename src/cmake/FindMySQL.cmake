# FindMySQL
# ---------
# Locate the MySQL client library, or the MariaDB client that stands in for it on Red Hat-family
# systems such as AlmaLinux 9.
#
# CMake ships no FindMySQL module and the client ships no CMake package. Like the SCons
# AddMySQL, this module asks mysql_config: its -I flags give the include directories and its
# -l/-L flags name the client library (mysqlclient, or mariadb when the MariaDB connector
# provides mysql_config). Without mysql_config, the headers and libmysqlclient are searched
# in the standard locations. MySQL_ROOT works as for any CMake package.
#
# Resulting target:
#  MySQL::MySQL — client library with its include directories

find_program(MYSQL_CONFIG_EXECUTABLE mysql_config)

set(_mysql_names mysqlclient mariadb)
set(_mysql_lib_dirs "")
set(_mysql_include_dirs "")
if(MYSQL_CONFIG_EXECUTABLE)
  execute_process(COMMAND "${MYSQL_CONFIG_EXECUTABLE}" --include
    OUTPUT_VARIABLE _mysql_cflags OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND "${MYSQL_CONFIG_EXECUTABLE}" --libs
    OUTPUT_VARIABLE _mysql_libs OUTPUT_STRIP_TRAILING_WHITESPACE)
  separate_arguments(_mysql_cflags UNIX_COMMAND "${_mysql_cflags}")
  separate_arguments(_mysql_libs UNIX_COMMAND "${_mysql_libs}")
  foreach(_flag IN LISTS _mysql_cflags)
    if(_flag MATCHES "^-I(.+)")
      list(APPEND _mysql_include_dirs "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  foreach(_flag IN LISTS _mysql_libs)
    if(_flag MATCHES "^-L(.+)")
      list(APPEND _mysql_lib_dirs "${CMAKE_MATCH_1}")
    elseif(_flag MATCHES "^-l(mysqlclient|mariadb|perconaserverclient)$")
      set(_mysql_names "${CMAKE_MATCH_1}")
    endif()
  endforeach()
endif()

find_path(MYSQL_INCLUDE_DIR
  NAMES mysql.h
  HINTS ${_mysql_include_dirs}
  PATH_SUFFIXES mysql mariadb)

find_library(MYSQL_LIBRARY
  NAMES ${_mysql_names}
  HINTS ${_mysql_lib_dirs}
  PATH_SUFFIXES mysql mariadb)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(MySQL REQUIRED_VARS MYSQL_LIBRARY MYSQL_INCLUDE_DIR)

if(MySQL_FOUND AND NOT TARGET MySQL::MySQL)
  # The shared client library records its own dependencies (ssl, zlib, ...), so only the
  # library itself is linked.
  list(PREPEND _mysql_include_dirs "${MYSQL_INCLUDE_DIR}")
  list(REMOVE_DUPLICATES _mysql_include_dirs)
  add_library(MySQL::MySQL UNKNOWN IMPORTED)
  set_target_properties(MySQL::MySQL PROPERTIES
    IMPORTED_LOCATION "${MYSQL_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${_mysql_include_dirs}")
endif()

mark_as_advanced(MYSQL_CONFIG_EXECUTABLE MYSQL_INCLUDE_DIR MYSQL_LIBRARY)
