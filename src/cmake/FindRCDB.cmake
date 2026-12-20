# FindRCDB
# --------
# Locate the C++ interface of RCDB, the GlueX run conditions database.
#
# halld_recon uses RCDB header-only: the database back ends are reached through MySQL
# and SQLite, which halld_recon links itself. RCDB_HOME points at the RCDB source tree
# (headers in <prefix>/cpp/include); RCDB_ROOT works as for any CMake package.
#
# halld_recon needs RCDB 2.4.0 or newer, where Condition::ToJsonDocument() returns a
# tao::json::value (older releases return a rapidjson::Document and the TRIGGER library
# fails to compile). The headers carry no version number, so the check reads that API.
#
# Resulting target:
#  RCDB::rcdb — header-only interface target

find_path(RCDB_INCLUDE_DIR
  NAMES RCDB/Connection.h
  HINTS ENV RCDB_HOME
  PATH_SUFFIXES cpp/include)

if(RCDB_INCLUDE_DIR AND EXISTS "${RCDB_INCLUDE_DIR}/RCDB/Condition.h")
  file(STRINGS "${RCDB_INCLUDE_DIR}/RCDB/Condition.h" _rcdb_tao_api
    REGEX "tao::json::value[ \t]+ToJsonDocument")
  if(_rcdb_tao_api)
    set(RCDB_HAS_TAO_JSON_API TRUE)
  endif()
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(RCDB
  REQUIRED_VARS RCDB_INCLUDE_DIR RCDB_HAS_TAO_JSON_API
  REASON_FAILURE_MESSAGE "halld_recon needs RCDB 2.4.0 or newer (Condition::ToJsonDocument returning tao::json::value). Set RCDB_HOME to such a tree.")

if(RCDB_FOUND AND NOT TARGET RCDB::rcdb)
  # The headers compile their MySQL and SQLite providers under RCDB_MYSQL and RCDB_SQLITE,
  # and then include the client headers of both databases.
  find_package(MySQL REQUIRED)
  find_package(SQLiteCpp CONFIG REQUIRED)
  add_library(RCDB::rcdb INTERFACE IMPORTED)
  set_target_properties(RCDB::rcdb PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${RCDB_INCLUDE_DIR}"
    INTERFACE_COMPILE_DEFINITIONS "RCDB_MYSQL=1;RCDB_SQLITE=1"
    INTERFACE_LINK_LIBRARIES "MySQL::MySQL;SQLiteCpp")
endif()

mark_as_advanced(RCDB_INCLUDE_DIR)
