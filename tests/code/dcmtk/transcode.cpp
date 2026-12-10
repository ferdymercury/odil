#define BOOST_TEST_MODULE dcmtk_transcode
#include <boost/test/unit_test.hpp>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

#include <dcmtk/dcmdata/dctk.h>
#include <dcmtk/dcmdata/dcistrmb.h>
#include <dcmtk/dcmjpls/djdecode.h>

#include "odil/DataSet.h"
#include "odil/Exception.h"
#include "odil/Reader.h"
#include "odil/Value.h"
#include "odil/dcmtk/transcode.h"
#include "odil/registry.h"

namespace {

std::shared_ptr<odil::DataSet> make_test_dataset()
{
    auto ds = std::make_shared<odil::DataSet>();
    ds->add(odil::registry::SOPClassUID, {odil::registry::SecondaryCaptureImageStorage});
    ds->add(odil::registry::SOPInstanceUID, {"1.2.826.0.1.3680043.8.498.1"});
    ds->add(odil::registry::SamplesPerPixel, {1});
    ds->add(odil::registry::PhotometricInterpretation, {"MONOCHROME2"});
    ds->add(odil::registry::Rows, {16});
    ds->add(odil::registry::Columns, {16});
    ds->add(odil::registry::BitsAllocated, {8});
    ds->add(odil::registry::BitsStored, {8});
    ds->add(odil::registry::HighBit, {7});
    ds->add(odil::registry::PixelRepresentation, {0});

    odil::Value::Binary::value_type pixels(16 * 16);
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        pixels[i] = static_cast<std::uint8_t>(i);
    }
    ds->add(odil::registry::PixelData, odil::Value::Binary{pixels}, odil::VR::OB);
    return ds;
}

} // namespace

BOOST_AUTO_TEST_CASE(TranscodeRLE)
{
    auto const original = make_test_dataset();

    auto const encoded = odil::dcmtk::transcode(original, odil::registry::RLELossless);
    BOOST_REQUIRE(encoded->has(odil::registry::PixelData));
    BOOST_REQUIRE(encoded->is_binary(odil::registry::PixelData));
    BOOST_REQUIRE_EQUAL(encoded->as_binary(odil::registry::PixelData).size(),
                        2);
    BOOST_REQUIRE(encoded->as_binary(odil::registry::PixelData)[0].empty());
    BOOST_REQUIRE(!encoded->as_binary(odil::registry::PixelData)[1].empty());

    auto const decoded =
        odil::dcmtk::transcode(encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData)
                  == original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(TranscodeJPEGLossless)
{
    auto const original = make_test_dataset();

    auto const encoded = odil::dcmtk::transcode(original,
                                                odil::registry::JPEGLosslessSV1,
                                                odil::dcmtk::JPEGLosslessParameters{1, 0});
    BOOST_REQUIRE_EQUAL(encoded->as_binary(odil::registry::PixelData).size(),
                        2);
    BOOST_REQUIRE(encoded->as_binary(odil::registry::PixelData)[0].empty());
    BOOST_REQUIRE(!encoded->as_binary(odil::registry::PixelData)[1].empty());

    auto const decoded =
        odil::dcmtk::transcode(encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData)
                  == original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(TranscodeJPEGLossy)
{
    auto const original = make_test_dataset();

    auto const encoded = odil::dcmtk::transcode(original,
                                                odil::registry::JPEGBaseline8Bit,
                                                odil::dcmtk::JPEGLossyParameters{95});
    BOOST_REQUIRE_EQUAL(encoded->as_binary(odil::registry::PixelData).size(),
                        2);
    BOOST_REQUIRE(encoded->as_binary(odil::registry::PixelData)[0].empty());
    BOOST_REQUIRE(!encoded->as_binary(odil::registry::PixelData)[1].empty());

    auto const decoded =
        odil::dcmtk::transcode(encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE_EQUAL(decoded->as_binary(odil::registry::PixelData).size(), 1);
    BOOST_REQUIRE_EQUAL(decoded->as_binary(odil::registry::PixelData)[0].size(),
                        original->as_binary(odil::registry::PixelData)[0].size());
}

BOOST_AUTO_TEST_CASE(TranscodeJPEGLS)
{
    auto const original = make_test_dataset();

    auto const encoded = odil::dcmtk::transcode(original,
                                                odil::registry::JPEGLSLossless,
                                                odil::dcmtk::JPEGLSParameters{true, 0});
    BOOST_REQUIRE_EQUAL(encoded->as_binary(odil::registry::PixelData).size(),
                        2);
    BOOST_REQUIRE(encoded->as_binary(odil::registry::PixelData)[0].empty());
    BOOST_REQUIRE(!encoded->as_binary(odil::registry::PixelData)[1].empty());

    auto const decoded =
        odil::dcmtk::transcode(encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData)
                  == original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(WriteFileStreamRoundTrip)
{
    auto const original = make_test_dataset();
    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);

    odil::dcmtk::write_file(original, stream, odil::registry::RLELossless);

    stream.seekg(0);
    auto const file = odil::Reader::read_file(stream);
    BOOST_REQUIRE_EQUAL(file.first->as_string(odil::registry::TransferSyntaxUID)[0],
                        odil::registry::RLELossless);

    auto const decoded = odil::dcmtk::transcode(
        file.second, odil::registry::ExplicitVRLittleEndian, boost::blank{},
        file.first->as_string(odil::registry::TransferSyntaxUID)[0]);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData)
                  == original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(UnknownTransferSyntaxThrows)
{
    auto const original = make_test_dataset();
    BOOST_REQUIRE_THROW(odil::dcmtk::transcode(original, "1.2.3.4.5.99999"), odil::Exception);
}

std::shared_ptr<odil::DataSet> make_16bit_test_dataset()
{
    auto ds = std::make_shared<odil::DataSet>();
    ds->add(odil::registry::SOPClassUID, {odil::registry::CTImageStorage});
    ds->add(odil::registry::SOPInstanceUID, {"1.2.826.0.1.3680043.8.498.2"});
    ds->add(odil::registry::SamplesPerPixel, {1});
    ds->add(odil::registry::PhotometricInterpretation, {"MONOCHROME2"});
    ds->add(odil::registry::Rows, {16});
    ds->add(odil::registry::Columns, {16});
    ds->add(odil::registry::BitsAllocated, {16});
    ds->add(odil::registry::BitsStored, {12});
    ds->add(odil::registry::HighBit, {11});
    ds->add(odil::registry::PixelRepresentation, {0});

    odil::Value::Binary::value_type pixels(16 * 16 * 2);
    for(std::size_t i = 0; i < 16 * 16; ++i)
    {
        auto const value = static_cast<std::uint16_t>((i * 16) & 0x0FFF);
        pixels[2 * i] = static_cast<std::uint8_t>(value & 0xFF);
        pixels[2 * i + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
    }
    ds->add(odil::registry::PixelData, odil::Value::Binary{pixels},
            odil::VR::OW);
    return ds;
}

std::shared_ptr<odil::DataSet> make_rgb_test_dataset()
{
    auto ds = std::make_shared<odil::DataSet>();
    ds->add(odil::registry::SOPClassUID,
            {odil::registry::SecondaryCaptureImageStorage});
    ds->add(odil::registry::SOPInstanceUID, {"1.2.826.0.1.3680043.8.498.3"});
    ds->add(odil::registry::SamplesPerPixel, {3});
    ds->add(odil::registry::PhotometricInterpretation, {"RGB"});
    ds->add(odil::registry::PlanarConfiguration, {0});
    ds->add(odil::registry::Rows, {16});
    ds->add(odil::registry::Columns, {16});
    ds->add(odil::registry::BitsAllocated, {8});
    ds->add(odil::registry::BitsStored, {8});
    ds->add(odil::registry::HighBit, {7});
    ds->add(odil::registry::PixelRepresentation, {0});

    odil::Value::Binary::value_type pixels(16 * 16 * 3);
    for(std::size_t i = 0; i < 16 * 16; ++i)
    {
        pixels[3 * i] = static_cast<std::uint8_t>(i);
        pixels[3 * i + 1] = static_cast<std::uint8_t>(255 - i);
        pixels[3 * i + 2] = static_cast<std::uint8_t>((i * 3) & 0xFF);
    }
    ds->add(odil::registry::PixelData, odil::Value::Binary{pixels},
            odil::VR::OB);
    return ds;
}

BOOST_AUTO_TEST_CASE(Transcode16BitJPEGLosslessAndJPEGLS)
{
    auto const original = make_16bit_test_dataset();

    // 12-bit stored in 16-bit OW -> JPEG Lossless SV1
    auto const jpeg_encoded =
        odil::dcmtk::transcode(original, odil::registry::JPEGLosslessSV1,
                               odil::dcmtk::JPEGLosslessParameters{1, 0});
    BOOST_REQUIRE_EQUAL(
        jpeg_encoded->as_binary(odil::registry::PixelData).size(), 2);
    auto const jpeg_decoded = odil::dcmtk::transcode(
        jpeg_encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(jpeg_decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));

    // 12-bit stored in 16-bit OW -> JPEG-LS Lossless
    auto const jpegls_encoded =
        odil::dcmtk::transcode(original, odil::registry::JPEGLSLossless,
                               odil::dcmtk::JPEGLSParameters{true, 0});
    BOOST_REQUIRE_EQUAL(
        jpegls_encoded->as_binary(odil::registry::PixelData).size(), 2);
    auto const jpegls_decoded = odil::dcmtk::transcode(
        jpegls_encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(jpegls_decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(TranscodeRGB)
{
    auto const original = make_rgb_test_dataset();

    // RGB -> RLE Lossless round-trip
    auto const rle_encoded =
        odil::dcmtk::transcode(original, odil::registry::RLELossless);
    BOOST_REQUIRE_EQUAL(
        rle_encoded->as_binary(odil::registry::PixelData).size(), 2);
    auto const rle_decoded = odil::dcmtk::transcode(
        rle_encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(rle_decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));

    // RGB -> JPEG-LS Lossless round-trip
    auto const jpegls_encoded =
        odil::dcmtk::transcode(original, odil::registry::JPEGLSLossless,
                               odil::dcmtk::JPEGLSParameters{true, 0});
    BOOST_REQUIRE_EQUAL(
        jpegls_encoded->as_binary(odil::registry::PixelData).size(), 2);
    auto const jpegls_decoded = odil::dcmtk::transcode(
        jpegls_encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(jpegls_decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(CompressedToCompressedWriteFile)
{
    auto const original = make_16bit_test_dataset();

    // Step 1: Write RLE-compressed DICOM stream
    std::stringstream rle_stream(std::ios::in | std::ios::out |
                                 std::ios::binary);
    odil::dcmtk::write_file(original, rle_stream, odil::registry::RLELossless);

    // Step 2: Read back RLE dataset (TransferSyntaxUID is only in meta info)
    rle_stream.seekg(0);
    auto const rle_file = odil::Reader::read_file(rle_stream);
    BOOST_REQUIRE_EQUAL(
        rle_file.first->as_string(odil::registry::TransferSyntaxUID)[0],
        odil::registry::RLELossless);

    // Step 3: Re-encode directly from RLE -> JPEG-LS Lossless via write_file
    std::stringstream jpegls_stream(std::ios::in | std::ios::out |
                                    std::ios::binary);
    odil::dcmtk::write_file(
        rle_file.second, jpegls_stream, odil::registry::JPEGLSLossless,
        odil::dcmtk::JPEGLSParameters{true, 0}, nullptr,
        odil::Writer::ItemEncoding::ExplicitLength, false,
        rle_file.first->as_string(odil::registry::TransferSyntaxUID)[0]);

    // Step 4: Read back JPEG-LS file, decode to uncompressed, verify
    // bit-exactness
    jpegls_stream.seekg(0);
    auto const jpegls_file = odil::Reader::read_file(jpegls_stream);
    BOOST_REQUIRE_EQUAL(
        jpegls_file.first->as_string(odil::registry::TransferSyntaxUID)[0],
        odil::registry::JPEGLSLossless);

    auto const decoded = odil::dcmtk::transcode(
        jpegls_file.second, odil::registry::ExplicitVRLittleEndian,
        boost::blank{},
        jpegls_file.first->as_string(odil::registry::TransferSyntaxUID)[0]);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));
}

std::shared_ptr<odil::DataSet> make_multiframe_test_dataset(int num_frames = 3)
{
    auto ds = std::make_shared<odil::DataSet>();
    ds->add(
        odil::registry::SOPClassUID,
        {odil::registry::MultiFrameGrayscaleByteSecondaryCaptureImageStorage});
    ds->add(odil::registry::SOPInstanceUID, {"1.2.826.0.1.3680043.8.498.4"});
    ds->add(odil::registry::SamplesPerPixel, {1});
    ds->add(odil::registry::PhotometricInterpretation, {"MONOCHROME2"});
    ds->add(odil::registry::Rows, {16});
    ds->add(odil::registry::Columns, {16});
    ds->add(odil::registry::NumberOfFrames, {num_frames});
    ds->add(odil::registry::BitsAllocated, {8});
    ds->add(odil::registry::BitsStored, {8});
    ds->add(odil::registry::HighBit, {7});
    ds->add(odil::registry::PixelRepresentation, {0});

    std::size_t const frame_size = 16 * 16;
    odil::Value::Binary::value_type pixels(frame_size * num_frames);
    for(int f = 0; f < num_frames; ++f)
    {
        for(std::size_t i = 0; i < frame_size; ++i)
        {
            pixels[f * frame_size + i] =
                static_cast<std::uint8_t>((i + f * 37) & 0xFF);
        }
    }
    ds->add(odil::registry::PixelData, odil::Value::Binary{pixels},
            odil::VR::OB);
    return ds;
}

BOOST_AUTO_TEST_CASE(TranscodeMultiFrame)
{
    int const num_frames = 3;
    auto const original = make_multiframe_test_dataset(num_frames);

    // Encode 3-frame dataset to JPEG-LS Lossless
    auto const encoded =
        odil::dcmtk::transcode(original, odil::registry::JPEGLSLossless,
                               odil::dcmtk::JPEGLSParameters{true, 0});

    // Index 0 = empty Basic Offset Table, indices 1..3 = 3 compressed frames
    auto const & fragments = encoded->as_binary(odil::registry::PixelData);
    BOOST_REQUIRE_EQUAL(fragments.size(),
                        static_cast<std::size_t>(num_frames + 1));
    BOOST_REQUIRE(fragments[0].empty());
    for(int f = 1; f <= num_frames; ++f)
    {
        BOOST_REQUIRE(!fragments[f].empty());
    }

    // In-memory decode back to Explicit VR Little Endian
    auto const decoded =
        odil::dcmtk::transcode(encoded, odil::registry::ExplicitVRLittleEndian);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));

    // Full write_file -> Reader::read_file -> decode round-trip
    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    odil::dcmtk::write_file(original, stream, odil::registry::RLELossless);

    stream.seekg(0);
    auto const file = odil::Reader::read_file(stream);
    auto const file_decoded = odil::dcmtk::transcode(
        file.second, odil::registry::ExplicitVRLittleEndian, boost::blank{},
        file.first->as_string(odil::registry::TransferSyntaxUID)[0]);
    BOOST_REQUIRE(file_decoded->as_binary(odil::registry::PixelData) ==
                  original->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(TranscodeSigned16BitCTPhantom)
{
    auto ds = std::make_shared<odil::DataSet>();
    ds->add(odil::registry::SOPClassUID, {odil::registry::CTImageStorage});
    ds->add(odil::registry::SOPInstanceUID, {"1.2.826.0.1.3680043.8.498.5"});
    ds->add(odil::registry::SamplesPerPixel, {1});
    ds->add(odil::registry::PhotometricInterpretation, {"MONOCHROME2"});
    ds->add(odil::registry::Rows, {16});
    ds->add(odil::registry::Columns, {16});
    ds->add(odil::registry::BitsAllocated, {16});
    ds->add(odil::registry::BitsStored, {16});
    ds->add(odil::registry::HighBit, {15});
    ds->add(odil::registry::PixelRepresentation, {1});

    // Signed 16-bit phantom: air (-1000 HU) margin with water (0 HU) center
    odil::Value::Binary::value_type pixels(16 * 16 * 2);
    for(int r = 0; r < 16; ++r)
    {
        for(int c = 0; c < 16; ++c)
        {
            std::int16_t const hu =
                (r >= 4 && r < 12 && c >= 4 && c < 12) ? 0 : -1000;
            auto const raw = static_cast<std::uint16_t>(hu);
            std::size_t const idx = (r * 16 + c) * 2;
            pixels[idx] = static_cast<std::uint8_t>(raw & 0xFF);
            pixels[idx + 1] = static_cast<std::uint8_t>((raw >> 8) & 0xFF);
        }
    }
    ds->add(odil::registry::PixelData, odil::Value::Binary{pixels},
            odil::VR::OW);

    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    odil::dcmtk::write_file(ds, stream, odil::registry::JPEGLSLossless,
                            odil::dcmtk::JPEGLSParameters{true, 0});

    stream.seekg(0);
    auto const file = odil::Reader::read_file(stream);
    auto const decoded = odil::dcmtk::transcode(
        file.second, odil::registry::ExplicitVRLittleEndian, boost::blank{},
        file.first->as_string(odil::registry::TransferSyntaxUID)[0]);
    BOOST_REQUIRE(decoded->as_binary(odil::registry::PixelData) ==
                  ds->as_binary(odil::registry::PixelData));
}

BOOST_AUTO_TEST_CASE(StringISAndDSToDcmtk)
{
    auto const dataset = std::make_shared<odil::DataSet>();
    dataset->add(odil::registry::SOPClassUID, {odil::registry::CTImageStorage});
    dataset->add(odil::registry::SOPInstanceUID,
                 {"1.2.826.0.1.3680043.8.498.6"});
    dataset->add(odil::registry::SeriesNumber, {"42"});
    dataset->add(odil::registry::WindowCenter, {"-500.5", "40"});

    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    odil::dcmtk::write_file(dataset, stream,
                            odil::registry::ExplicitVRLittleEndian);

    stream.seekg(0);
    auto const file = odil::Reader::read_file(stream);
    BOOST_REQUIRE_EQUAL(file.second->as_int(odil::registry::SeriesNumber)[0],
                        42);
    BOOST_REQUIRE_CLOSE(file.second->as_real(odil::registry::WindowCenter)[0],
                        -500.5, 1e-6);
    BOOST_REQUIRE_CLOSE(file.second->as_real(odil::registry::WindowCenter)[1],
                        40.0, 1e-6);
}

BOOST_AUTO_TEST_CASE(WriteFileSetsMetaInformationTransferSyntax)
{
    auto ds = std::make_shared<odil::DataSet>();
    ds->add(odil::registry::SOPClassUID, {odil::registry::CTImageStorage});
    ds->add(odil::registry::SOPInstanceUID, {"1.2.826.0.1.3680043.8.498.7"});
    ds->add(odil::registry::SamplesPerPixel, {1});
    ds->add(odil::registry::PhotometricInterpretation, {"MONOCHROME2"});
    ds->add(odil::registry::Rows, {110});
    ds->add(odil::registry::Columns, {360});
    ds->add(odil::registry::BitsAllocated, {16});
    ds->add(odil::registry::BitsStored, {16});
    ds->add(odil::registry::HighBit, {15});
    ds->add(odil::registry::PixelRepresentation, {1});
    ds->add(odil::registry::RescaleIntercept, {"0"});
    ds->add(odil::registry::RescaleSlope, {"1"});

    odil::Value::Binary::value_type pixels(110 * 360 * 2, 0);
    ds->add(odil::registry::PixelData, odil::Value::Binary{pixels},
            odil::VR::OW);

    std::string const path = "/tmp/test_jpegls_slicer.dcm";
    {
        std::ofstream stream(path, std::ios::binary);
        odil::dcmtk::write_file(ds, stream, odil::registry::JPEGLSLossless,
                                odil::dcmtk::JPEGLSParameters{true, 0});
    }

    DJLSDecoderRegistration::registerCodecs();
    DcmFileFormat dcm_file;
    OFCondition status = dcm_file.loadFile(path.c_str());
    BOOST_REQUIRE_MESSAGE(status.good(), status.text());
    status = dcm_file.getDataset()->loadAllDataIntoMemory();
    BOOST_REQUIRE_MESSAGE(status.good(), status.text());
    status = dcm_file.getDataset()->chooseRepresentation(
        EXS_LittleEndianExplicit, nullptr);
    BOOST_REQUIRE_MESSAGE(status.good(), status.text());
    DJLSDecoderRegistration::cleanup();
    std::remove(path.c_str());
}
