#ifndef RNG_H
#define RNG_H

#include <algorithm>
#include <functional>
#include <random>
#include <stdexcept>
#include <vector>

/**
 * @brief A class for managing random number generation.
 *
 * Usage example:
 * @code
 *     // Create RNG with a specific seed
 *     RNG rng(42);
 *
 *     // Or create with auto-generated seed
 *     RNG defaultRng;
 *
 *     // Generate random numbers
 *     int64_t randomInt = rng.getRandomInt(0, 100);      // Range [0, 100]
 *     int64_t anotherInt = rng.getRandomInt(50);         // Range [0, 50]
 *     double randomProb = rng.getRandomDouble();         // Range [0.0, 1.0]
 * @endcode
 */
class RNG {
   public:
    /**
     * @brief Constructor that optionally takes a seed
     * @param seed The seed value for the random number generator. If not provided, one will be generated.
     */
    explicit RNG(unsigned int seed = generateSeed());

    /**
     * @brief Gets the seed used to initialize this RNG
     * @return The seed value
     */
    unsigned int getSeed() const;

    /**
     * @brief Generates a random integer in the range [min, max] (inclusive)
     * @param min Lower bound of the range
     * @param max Upper bound of the range
     * @return Random integer in the specified range
     */
    int getRandomInt(int min, int max);

    /**
     * @brief Generates a random integer in the range [0, max] (inclusive)
     * @param max Upper bound of the range
     * @return Random integer in the range [0, max]
     */
    int getRandomInt(int max);

    /**
     * @brief Generates a random double in the range [0.0, 1.0)
     * @return Random double between 0 and 1
     */
    double getRandomDouble();

    /**
     * @brief Creates a reusable generator function for random integers in the range [min, max] (inclusive)
     * @param min Lower bound of the range
     * @param max Upper bound of the range
     * @return A function that generates random integers in the specified range when called
     */
    std::function<int()> createIntGenerator(int min, int max);

    /**
     * @brief Selects an index from a vector based on weighted probabilities
     * @param weights Vector of weights (must be non-negative)
     * @return Selected index based on the weighted distribution
     * @throws std::invalid_argument if weights is empty or contains negative values
     */
    int getWeightedIndex(const std::vector<double>& weights);

    /**
     * @brief Randomly shuffles elements in a range
     * @param first Iterator to the beginning of the range
     * @param last Iterator to the end of the range
     */
    template <typename RandomIt>
    void shuffle(RandomIt first, RandomIt last) {
        std::shuffle(first, last, this->generator);
    }

   private:
    /**
     * @brief Generates a seed using the current time
     * @return A seed value generated from the current time
     */
    static unsigned int generateSeed();

    std::mt19937 generator;                           ///< Mersenne Twister generator
    std::uniform_real_distribution<double> realDist;  ///< Distribution for getRandomDouble
    unsigned int seed;                                ///< Stored seed value
};

#endif  // RNG_H
