#include <cmath>
#include <iostream>
#include <xix/paint.hpp>

namespace
{

int failures{};

void check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}

auto rect(float x, float y, float width, float height) -> xix::rectangle_t<float>
{
    return { { x, y }, { width, height } };
}

auto same(const xix::rectangle_t<float>& lhs, const xix::rectangle_t<float>& rhs) -> bool
{
    const auto near = [](float a, float b) { return std::abs(a - b) < 1e-3F; };
    return near(lhs.location.x, rhs.location.x) && near(lhs.location.y, rhs.location.y)
           && near(lhs.extent.width, rhs.extent.width) && near(lhs.extent.height, rhs.extent.height);
}

auto placed(
    xix::rectangle_t<float> source,
    xix::rectangle_t<float> box,
    xix::fit_t fit,
    xix::rectangle_t<float> expected_source,
    xix::rectangle_t<float> expected_destination) -> bool
{
    const auto placement = xix::fit_image(source, box, fit);
    return placement && same(placement->source, expected_source) && same(placement->destination, expected_destination);
}

void test_fit_image()
{
    const auto image = rect(0, 0, 40, 20);
    const auto box = rect(10, 10, 20, 20);
    check(placed(image, box, xix::fit_t::stretch, image, box), "stretch fills the box with the whole image");
    check(
        placed(image, box, xix::fit_t::contain, image, rect(10, 15, 20, 10)),
        "contain letterboxes the whole image in the box");
    check(placed(image, box, xix::fit_t::cover, rect(10, 0, 20, 20), box), "cover crops the centre of the image");
    check(placed(image, box, xix::fit_t::none, rect(10, 0, 20, 20), box), "none crops the image at its natural size");
    check(
        placed(rect(0, 0, 4, 4), box, xix::fit_t::none, rect(0, 0, 4, 4), rect(18, 18, 4, 4)),
        "none centres small images without scaling");
    check(
        placed(rect(40, 8, 40, 20), box, xix::fit_t::cover, rect(50, 8, 20, 20), box),
        "atlas regions keep their source offset");
    check(
        !xix::fit_image(image, rect(0, 0, 0, 10), xix::fit_t::contain)
            && !xix::fit_image(rect(0, 0, 0, 5), box, xix::fit_t::stretch),
        "empty boxes and images place nothing");
}

void test_fit_image_stays_inside_source()
{
    bool inside = true;
    for (int width = 1; width < 200; ++width)
    {
        for (int height = 1; height < 200; ++height)
        {
            for (const auto fit : { xix::fit_t::stretch, xix::fit_t::contain, xix::fit_t::cover, xix::fit_t::none })
            {
                const auto placement = xix::fit_image(
                    rect(0, 0, 620, 300), rect(width * 0.37F, height * 0.71F, width * 1.37F, height * 0.93F), fit);
                inside = inside && placement && placement->source.location.x >= 0 && placement->source.location.y >= 0
                         && placement->source.location.x + placement->source.extent.width <= 620
                         && placement->source.location.y + placement->source.extent.height <= 300;
            }
        }
    }
    check(inside, "rounding never maps the visible part outside the source image");
}

void test_composition()
{
    const auto box = rect(0, 0, 10, 10);
    check(xix::paint::nothing()(box).empty() && xix::paint::solid({})(box).size() == 1, "primitives produce operations");
    check(
        xix::paint::layers({ xix::paint::solid({}), {}, xix::paint::outline({}), xix::paint::nothing() })(box).size() == 5,
        "layers concatenate their scenes and skip empty paints");
    check(xix::paint::outline({}, 10)(box).size() == 2, "outlines wider than half the box draw no empty edges");
    check(xix::paint::inset(2, {})(box).empty(), "inset of an empty paint draws nothing");
}

}  // namespace

int main()
{
    test_fit_image();
    test_fit_image_stays_inside_source();
    test_composition();
    return failures == 0 ? 0 : 1;
}
