#include "odil/dcmtk/transcode.h"

#include <fstream>
#include <memory>

#include <dcmtk/config/osconfig.h>
#include <dcmtk/dcmdata/dcdatset.h>
#include <dcmtk/dcmdata/dcdeftag.h>
#include <dcmtk/dcmdata/dcpixel.h>
#include <dcmtk/dcmdata/dcpixseq.h>
#include <dcmtk/dcmdata/dcpxitem.h>
#include <dcmtk/dcmdata/dcrledrg.h>
#include <dcmtk/dcmdata/dcrleerg.h>
#include <dcmtk/dcmimage/diregist.h>
#include <dcmtk/dcmjpeg/djdecode.h>
#include <dcmtk/dcmjpeg/djencode.h>
#include <dcmtk/dcmjpeg/djrplol.h>
#include <dcmtk/dcmjpeg/djrploss.h>
#include <dcmtk/dcmjpls/djdecode.h>
#include <dcmtk/dcmjpls/djencode.h>
#include <dcmtk/dcmjpls/djrparam.h>
#include <dcmtk/oflog/oflog.h>

#include "odil/dcmtk/Exception.h"
#include "odil/dcmtk/conversion.h"

namespace odil
{
namespace dcmtk
{

namespace
{

bool is_encapsulated_xfer(DcmXfer const & xfer)
{
#if OFFIS_DCMTK_VERSION_NUMBER >= 368
    return xfer.usesEncapsulatedFormat();
#else
    return xfer.isEncapsulated();
#endif
}

void ensure_codecs_registered()
{
    static bool const registered = []() {
        DcmRLEEncoderRegistration::registerCodecs();
        DcmRLEDecoderRegistration::registerCodecs();
        DJEncoderRegistration::registerCodecs();
        DJDecoderRegistration::registerCodecs();
        DJLSEncoderRegistration::registerCodecs();
        DJLSDecoderRegistration::registerCodecs();
        return true;
    }();
    (void)registered;
}

struct ParameterVisitor
    : public boost::static_visitor<std::unique_ptr<DcmRepresentationParameter>>
{
    result_type operator()(boost::blank const &) const
    { return nullptr; }

    result_type operator()(JPEGLosslessParameters const & p) const
    {
        return result_type(
            new DJ_RPLossless(p.selection_value, p.point_transform));
    }

    result_type operator()(JPEGLossyParameters const & p) const
    { return result_type(new DJ_RPLossy(p.quality)); }

    result_type operator()(JPEGLSParameters const & p) const
    {
        return result_type(new DJLSRepresentationParameter(
            p.near_lossless_deviation, p.lossless));
    }
};

void ensure_dcm_pixel_data(DataSet const & source, DcmDataset & dcm_dataset,
                           std::string const & source_transfer_syntax_uid)
{
    if(!source.has(registry::PixelData) ||
       !source.is_binary(registry::PixelData))
    {
        return;
    }

    delete dcm_dataset.remove(DCM_PixelData);

    E_TransferSyntax src_xfer = EXS_Unknown;
    if(!source_transfer_syntax_uid.empty())
    {
        src_xfer = DcmXfer(source_transfer_syntax_uid.c_str()).getXfer();
    }
    else if(source.has(registry::TransferSyntaxUID) &&
            source.is_string(registry::TransferSyntaxUID) &&
            !source.as_string(registry::TransferSyntaxUID).empty())
    {
        src_xfer =
            DcmXfer(source.as_string(registry::TransferSyntaxUID)[0].c_str())
                .getXfer();
    }

    const bool is_encapsulated =
        (src_xfer != EXS_Unknown &&
         is_encapsulated_xfer(DcmXfer(src_xfer))) ||
        source.as_binary(registry::PixelData).size() > 1;

    const auto & fragments = source.as_binary(registry::PixelData);
    auto pixel_data =
        std::unique_ptr<DcmPixelData>(new DcmPixelData(DCM_PixelData));

    if(!is_encapsulated && fragments.size() == 1)
    {
        auto const & raw = fragments[0];
        auto const vr = source.get_vr(registry::PixelData);
        if(vr == VR::OW)
        {
            pixel_data->setVR(EVR_OW);
            pixel_data->putUint16Array(
                reinterpret_cast<Uint16 const *>(raw.data()),
                static_cast<unsigned long>(raw.size() / 2));
        }
        else
        {
            pixel_data->setVR(EVR_OB);
            pixel_data->putUint8Array(raw.data(),
                                      static_cast<unsigned long>(raw.size()));
        }
    }
    else
    {
        pixel_data->setVR(EVR_OB);
        auto * seq = new DcmPixelSequence(DCM_PixelSequenceTag);
        if(fragments.size() == 1) { seq->insert(new DcmPixelItem(DCM_Item)); }
        for(auto const & frag : fragments)
        {
            auto * item = new DcmPixelItem(DCM_Item);
            if(!frag.empty())
            {
                item->putUint8Array(frag.data(),
                                    static_cast<unsigned long>(frag.size()));
            }
            seq->insert(item);
        }
        pixel_data->putOriginalRepresentation(src_xfer, nullptr, seq);
    }

    auto const insert_status = dcm_dataset.insert(pixel_data.release());
    if(insert_status.bad()) { throw dcmtk::Exception(insert_status); }
}

struct ScopedLogLevel
{
    OFLogger logger;
    decltype(OFLog::getLogger("").getLogLevel()) previous;
    bool active;

    explicit ScopedLogLevel(bool verbose)
        : logger(OFLog::getLogger("")), previous(logger.getLogLevel()),
          active(!verbose)
    {
        if(this->active) { this->logger.setLogLevel(OFLogger::WARN_LOG_LEVEL); }
    }

    ~ScopedLogLevel()
    {
        if(this->active) { this->logger.setLogLevel(this->previous); }
    }
};
}

std::shared_ptr<DataSet>
transcode(std::shared_ptr<const DataSet> const & dataset,
          std::string const & transfer_syntax_uid,
          CodecParameters const & parameters,
          std::string const & source_transfer_syntax_uid, bool verbose)
{
    ScopedLogLevel const log_guard(verbose);
    if(!dataset) { throw Exception("Cannot transcode null DataSet"); }

    ensure_codecs_registered();

    DcmXfer const xfer(transfer_syntax_uid.c_str());
    if(xfer.getXfer() == EXS_Unknown)
    {
        throw Exception("Unknown transfer syntax UID: " + transfer_syntax_uid);
    }

    auto dataset_without_pixels = std::make_shared<DataSet>(*dataset);
    if(dataset_without_pixels->has(registry::PixelData))
    {
        dataset_without_pixels->remove(registry::PixelData);
    }

    std::unique_ptr<DcmDataset> dcm_dataset(
        static_cast<DcmDataset *>(convert(dataset_without_pixels, true)));
    if(!dcm_dataset)
    {
        throw Exception("Could not convert DataSet to DcmDataset");
    }

    ensure_dcm_pixel_data(*dataset, *dcm_dataset, source_transfer_syntax_uid);

    auto const dcm_param = boost::apply_visitor(ParameterVisitor(), parameters);
    auto const status =
        dcm_dataset->chooseRepresentation(xfer.getXfer(), dcm_param.get());
    if(status.bad() || !dcm_dataset->canWriteXfer(xfer.getXfer()))
    {
        throw dcmtk::Exception(status);
    }

    auto result = convert(dcm_dataset.get());
    if(is_encapsulated_xfer(xfer))
    {
        DcmElement * element = nullptr;
        if(dcm_dataset->findAndGetElement(DCM_PixelData, element).good() &&
           element != nullptr)
        {
            auto * pixel_data = static_cast<DcmPixelData *>(element);
            DcmPixelSequence * seq = nullptr;
            if(pixel_data
                   ->getEncapsulatedRepresentation(xfer.getXfer(),
                                                   dcm_param.get(), seq)
                   .good() &&
               seq != nullptr)
            {
                odil::Value::Binary fragments;
                // Index 0: empty Basic Offset Table (matches Reader::read_file)
                fragments.emplace_back();
                // Indices 1..N: compressed frame fragments
                for(unsigned long i = 1; i < seq->card(); ++i)
                {
                    DcmPixelItem * item = nullptr;
                    if(seq->getItem(item, i).good() && item != nullptr)
                    {
                        Uint8 * data = nullptr;
                        item->getUint8Array(data);
                        unsigned long const length = item->getLength();
                        fragments.emplace_back(data, data + length);
                    }
                }
                result->remove(registry::PixelData);
                result->add(registry::PixelData, std::move(fragments), VR::OB);
            }
        }
        result->add(registry::TransferSyntaxUID, {transfer_syntax_uid});
    }
    return result;
}

void write_file(std::shared_ptr<const DataSet> const & dataset,
                std::ostream & stream, std::string const & transfer_syntax_uid,
                CodecParameters const & parameters,
                std::shared_ptr<const DataSet> const & meta_information,
                Writer::ItemEncoding item_encoding, bool use_group_length,
                std::string const & source_transfer_syntax_uid, bool verbose)
{
    auto effective_source_ts = source_transfer_syntax_uid;
    if(effective_source_ts.empty() && meta_information &&
       meta_information->has(registry::TransferSyntaxUID) &&
       meta_information->is_string(registry::TransferSyntaxUID) &&
       !meta_information->as_string(registry::TransferSyntaxUID).empty())
    {
        effective_source_ts =
            meta_information->as_string(registry::TransferSyntaxUID)[0];
    }

    auto transcoded = transcode(dataset, transfer_syntax_uid, parameters,
                                effective_source_ts, verbose);
    if(transcoded->has(registry::TransferSyntaxUID))
    {
        transcoded->remove(registry::TransferSyntaxUID);
    }
    Writer::write_file(transcoded, stream, meta_information,
                       transfer_syntax_uid, item_encoding, use_group_length);
}

void write_file(std::shared_ptr<const DataSet> const & dataset,
                std::string const & filename,
                std::string const & transfer_syntax_uid,
                CodecParameters const & parameters,
                std::shared_ptr<const DataSet> const & meta_information,
                Writer::ItemEncoding item_encoding, bool use_group_length,
                std::string const & source_transfer_syntax_uid, bool verbose)
{
    std::ofstream stream(filename, std::ios::binary);
    if(!stream)
    {
        throw Exception("Could not open file for writing: " + filename);
    }
    write_file(dataset, stream, transfer_syntax_uid, parameters,
               meta_information, item_encoding, use_group_length,
               source_transfer_syntax_uid, verbose);
}

}
}
