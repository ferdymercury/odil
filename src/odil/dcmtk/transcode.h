#ifndef _odil_dcmtk_transcode_h
#define _odil_dcmtk_transcode_h

#include <cstdint>
#include <memory>
#include <ostream>
#include <string>

#include <boost/variant.hpp>

#include "odil/DataSet.h"
#include "odil/Writer.h"
#include "odil/odil.h"
#include "odil/registry.h"

namespace odil {
namespace dcmtk {

struct ODIL_API JPEGLosslessParameters
{
    int selection_value;
    int point_transform;

    JPEGLosslessParameters(int selection_value = 6, int point_transform = 0)
        : selection_value(selection_value), point_transform(point_transform)
    {}
};

struct ODIL_API JPEGLossyParameters
{
    int quality;

    JPEGLossyParameters(int quality = 90) : quality(quality) {}
};

struct ODIL_API JPEGLSParameters
{
    bool lossless;
    int near_lossless_deviation;

    JPEGLSParameters(bool lossless = true, int near_lossless_deviation = 2)
        : lossless(lossless), near_lossless_deviation(near_lossless_deviation)
    {}
};

using CodecParameters
    = boost::variant<boost::blank, JPEGLosslessParameters, JPEGLossyParameters, JPEGLSParameters>;

ODIL_API std::shared_ptr<DataSet>
transcode(std::shared_ptr<const DataSet> const & dataset,
          std::string const & transfer_syntax_uid,
          CodecParameters const & parameters = boost::blank{},
          std::string const & source_transfer_syntax_uid = "",
          bool verbose = false);

ODIL_API void write_file(
    std::shared_ptr<const DataSet> const & dataset, std::ostream & stream,
    std::string const & transfer_syntax_uid = registry::ExplicitVRLittleEndian,
    CodecParameters const & parameters = boost::blank{},
    std::shared_ptr<const DataSet> const & meta_information = nullptr,
    Writer::ItemEncoding item_encoding = Writer::ItemEncoding::ExplicitLength,
    bool use_group_length = false,
    std::string const & source_transfer_syntax_uid = "", bool verbose = false);

ODIL_API void write_file(
    std::shared_ptr<const DataSet> const & dataset,
    std::string const & filename,
    std::string const & transfer_syntax_uid = registry::ExplicitVRLittleEndian,
    CodecParameters const & parameters = boost::blank{},
    std::shared_ptr<const DataSet> const & meta_information = nullptr,
    Writer::ItemEncoding item_encoding = Writer::ItemEncoding::ExplicitLength,
    bool use_group_length = false,
    std::string const & source_transfer_syntax_uid = "", bool verbose = false);

} // namespace dcmtk
} // namespace odil

#endif // _odil_dcmtk_transcode_h
